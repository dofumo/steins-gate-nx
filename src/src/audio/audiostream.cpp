#include "audiostream.h"
#include "../io/stream.h"
#include "../io/vfs.h"
#include "../log.h"

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

namespace Impacto {
namespace Audio {

std::vector<AudioStream::AudioStreamCreator>& AudioStream::GetRegistry() {
  static std::vector<AudioStreamCreator> registry;
  return registry;
}

AudioStream* AudioStream::Create(Io::Stream* stream) {
  for (auto f : GetRegistry()) {
    AudioStream* result = f(stream);
    if (result) return result;
  }
  ImpLog(LogLevel::Error, LogChannel::Audio, "No audio decoder found\n");
  return 0;
}

namespace {

struct Job {
  std::string Mountpoint, FileName;
  int64_t Id = -1;
  bool Loop = false;

  std::mutex Mutex;  // guards what follows
  bool Opened = false, Failed = false, Finished = false, Closed = false;
  struct Piece {
    int Position = 0, Samples = 0;
    std::vector<uint8_t> Data;
  };
  std::deque<Piece> Pieces;
  int ChannelCount = 2, SampleRate = 48000, BitDepth = 16, LoopStart = 0, LoopEnd = 0, Duration = 0;

  std::unique_ptr<AudioStream> Inner;  // the reader's own
};

constexpr size_t PieceBytes = 32 << 10, PiecesAhead = 8;  // 1.4 seconds of 48 kHz stereo

class Reader {
 public:
  static Reader& Get() {
    static Reader* reader = new Reader;  // (lives as long as the program)
    return *reader;
  }
  void Add(std::shared_ptr<Job> job) {
    std::lock_guard lock(Mutex);
    Jobs.push_back(std::move(job));
    Asked = true;
    Wake.notify_one();
  }
  // the program ends: on the Switch no thread may be left behind
  void End() {
    {
      std::lock_guard lock(Mutex);
      Stop = true;
      Wake.notify_one();
    }
    if (Worker.joinable()) Worker.join();
  }
  void Notify() {
    std::lock_guard lock(Mutex);
    Asked = true;
    Wake.notify_one();
  }

 private:
  Reader() : Worker([this] { Work(); }) {}

  // one step for this sound; true when there is more to do at once
  static bool Step(Job& job) {
    {
      std::lock_guard lock(job.Mutex);
      if (job.Closed || job.Failed || job.Finished || job.Pieces.size() >= PiecesAhead) return false;
    }
    if (!job.Inner) {
      Io::Stream* stream = nullptr;
      const IoError err = job.Id >= 0 ? Io::VfsOpen(job.Mountpoint, (uint32_t)job.Id, &stream)
                                      : Io::VfsOpen(job.Mountpoint, job.FileName, &stream);
      if (err == IoError_OK) {
        job.Inner.reset(AudioStream::Create(stream));
        if (!job.Inner) delete stream;
      } else {
        ImpLog(LogLevel::Error, LogChannel::Audio, "Could not open audio file {:d} {:s} from mountpoint {:s}!\n",
               job.Id, job.FileName, job.Mountpoint);
      }
      std::lock_guard lock(job.Mutex);
      if (!job.Inner) {
        job.Failed = true;
        return false;
      }
      const AudioStream& s = *job.Inner;
      job.ChannelCount = s.ChannelCount, job.SampleRate = s.SampleRate, job.BitDepth = s.BitDepth;
      job.LoopStart = s.LoopStart, job.LoopEnd = s.LoopEnd, job.Duration = s.Duration;
      job.Opened = true;
    }
    AudioStream& s = *job.Inner;
    const int end = job.Loop ? s.LoopEnd : s.Duration;
    Job::Piece piece;
    piece.Position = s.ReadPosition;
    piece.Data.resize(PieceBytes);
    const int want = std::min((int)(PieceBytes / s.BytesPerSample()), end - s.ReadPosition);
    piece.Samples = want > 0 ? s.Read(piece.Data.data(), want) : 0;
    piece.Data.resize((size_t)std::max(0, piece.Samples) * s.BytesPerSample());
    const bool atEnd = piece.Samples <= 0 || s.ReadPosition >= end;
    if (atEnd && job.Loop && s.LoopEnd > s.LoopStart) s.Seek(s.LoopStart);
    std::lock_guard lock(job.Mutex);
    if (atEnd && (!job.Loop || s.LoopEnd <= s.LoopStart)) job.Finished = true;
    if (piece.Samples > 0) job.Pieces.push_back(std::move(piece));
    return !job.Finished && job.Pieces.size() < PiecesAhead;
  }

  void Work() {
    std::unique_lock lock(Mutex);
    while (true) {
      Wake.wait(lock, [&] { return Asked || Stop; });
      if (Stop) return;
      Asked = false;
      std::vector<std::shared_ptr<Job>> jobs = Jobs;
      lock.unlock();
      bool more = false;
      // the first piece of each comes first: that is what somebody waits for
      for (auto& job : jobs) {
        bool fresh;
        {
          std::lock_guard l(job->Mutex);
          fresh = !job->Opened && !job->Failed && !job->Closed;
        }
        if (fresh) more |= Step(*job);
      }
      for (auto& job : jobs) more |= Step(*job);
      jobs.clear();
      lock.lock();
      std::vector<std::shared_ptr<Job>> gone;
      std::erase_if(Jobs, [&](auto& job) {
        std::lock_guard l(job->Mutex);
        const bool done = job->Closed || job->Failed || job->Finished;
        if (done) gone.push_back(job);
        return done;
      });
      if (more) Asked = true;
      if (!gone.empty()) {
        lock.unlock();
        for (auto& job : gone) job->Inner.reset();
        gone.clear();
        lock.lock();
      }
    }
  }

  std::mutex Mutex;
  std::condition_variable Wake;
  bool Asked = false;
  std::vector<std::shared_ptr<Job>> Jobs;
  bool Stop = false;
  std::thread Worker;  // last: it uses all of the above
};

// Stands in for the file: some code asks a sound for the number of its file
class NoStream : public Io::Stream {
 public:
  int64_t Read(void*, int64_t) override { return 0; }
  int64_t Seek(int64_t, int) override { return 0; }
  IoError Duplicate(Io::Stream**) override { return IoError_Fail; }
};

class BackgroundStream : public AudioStream {
 public:
  BackgroundStream(std::string mountpoint, std::string fileName, int64_t id, bool loop) : Data(std::make_shared<Job>()) {
    ChannelCount = 2, SampleRate = 48000, BitDepth = 16, Duration = 0;
    BaseStream = new NoStream;
    BaseStream->Meta.Id = (uint32_t)std::max<int64_t>(0, id);
    BaseStream->Meta.FileName = fileName;
    Data->Mountpoint = std::move(mountpoint), Data->FileName = std::move(fileName), Data->Id = id, Data->Loop = loop;
    Reader::Get().Add(Data);
  }
  ~BackgroundStream() {
    {
      std::lock_guard lock(Data->Mutex);
      Data->Closed = true;
    }
    Reader::Get().Notify();
  }

  Readiness Poll() override {
    if (Known) return Readiness::Ready;
    std::lock_guard lock(Data->Mutex);
    if (Data->Failed) return Readiness::Failed;
    // enough to go on with, so that it does not stutter at once
    if (!Data->Opened || (!Data->Finished && Data->Pieces.size() < 3)) return Readiness::Waiting;
    ChannelCount = Data->ChannelCount, SampleRate = Data->SampleRate, BitDepth = Data->BitDepth;
    LoopStart = Data->LoopStart, LoopEnd = Data->LoopEnd, Duration = Data->Duration;
    Known = true;
    return Readiness::Ready;
  }
  bool HasData() const override {
    std::lock_guard lock(Data->Mutex);
    return !Data->Pieces.empty();
  }
  int Read(void* buffer, int samples) override {
    int n = 0;
    {
      std::lock_guard lock(Data->Mutex);
      if (Data->Pieces.empty()) {
        if (Data->Finished) ReadPosition = Duration;
        return 0;
      }
      Job::Piece& piece = Data->Pieces.front();
      n = std::min(samples, piece.Samples - Used);
      std::memcpy(buffer, piece.Data.data() + (size_t)Used * BytesPerSample(), (size_t)n * BytesPerSample());
      ReadPosition = piece.Position + Used + n;
      Used += n;
      if (Used < piece.Samples) return n;
      Used = 0;
      Data->Pieces.pop_front();
      if (Data->Pieces.empty() && Data->Finished) ReadPosition = Duration;
    }
    Reader::Get().Notify();
    return n;
  }
  void Seek(int samples) override { ReadPosition = samples; }  // the reader goes round by itself

 private:
  std::shared_ptr<Job> Data;
  int Used = 0;  // samples of the first piece already given
  bool Known = false;
};

}  // namespace

void AudioStream::EndBackground() { Reader::Get().End(); }

std::unique_ptr<AudioStream> AudioStream::InBackground(std::string mountpoint, std::string fileName, int64_t id,
                                                       bool loop) {
  return std::make_unique<BackgroundStream>(std::move(mountpoint), std::move(fileName), id, loop);
}

bool AudioStream::AddAudioStreamCreator(AudioStreamCreator c) {
  GetRegistry().push_back(c);
  return true;
}

}  // namespace Audio
}  // namespace Impacto