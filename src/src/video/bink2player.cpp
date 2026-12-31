#include "bink2player.h"

#include "../io/physicalfilestream.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <optional>

#include <bink2.h>
#include <SDL3/SDL_timer.h>

#include "../audio/audiostream.h"
#include "../log.h"
#include "../profile/game.h"
#include "../renderer/renderer.h"

namespace Impacto {
namespace Video {

namespace {

constexpr size_t MaxQueued = 3;

constexpr double SoundAhead = 2.0;   // seconds of sound decoded in advance
constexpr double SoundStart = 0.25;  // and what must be there before it starts
constexpr double MaxLag = 0.5;       // so far may the picture fall behind the sound before the sound waits for it

}  // namespace

// The file in blocks: a thread of its own reads them ahead of the decoders. A film can have 200 MB, and the card
// gives some 20 to 60 MB in a second.
class Bink2Source {
 public:
  explicit Bink2Source(Io::Stream* stream) : File(stream), Size((size_t)stream->Meta.Size) {
    Worker = std::thread([this] { Work(); });
  }
  ~Bink2Source() {
    Close();
    if (Worker.joinable()) Worker.join();
    delete File;
  }
  void Close() {
    std::lock_guard lock(Mutex);
    Stop = true;
    Asked.notify_all();
    Came.notify_all();
  }
  size_t Bytes() const { return Size; }

  static int Read(void* user, unsigned long offset, void* dst, unsigned long count) {
    return static_cast<Bink2Source*>(user)->Read((size_t)offset, (uint8_t*)dst, (size_t)count);
  }

 private:
  static constexpr size_t Block = 256 << 10, Ahead = 10, Most = 72;
  struct Piece {
    std::vector<uint8_t> Data;
    uint64_t Used = 0;
  };

  int Read(size_t offset, uint8_t* dst, size_t count) {
    std::unique_lock lock(Mutex);
    while (count > 0) {
      const size_t block = offset / Block;
      auto it = Pieces.find(block);
      if (it == Pieces.end()) {
        Urgent = (long)block;
        Asked.notify_one();
        Came.wait(lock, [&] { return Stop || Broken || Pieces.contains(block); });
        if (Stop || Broken) return -1;
        it = Pieces.find(block);
      }
      it->second.Used = ++Clock;
      if (block + 1 > Next || block + Most / 2 < Next) Next = block + 1, Asked.notify_one();
      const size_t in = offset % Block;
      if (in >= it->second.Data.size()) return -1;
      const size_t n = std::min(count, it->second.Data.size() - in);
      std::memcpy(dst, it->second.Data.data() + in, n);
      dst += n, offset += n, count -= n;
    }
    return 0;
  }

  // the block to read now, or -1
  long Wanted() {
    if (Urgent >= 0) {
      const long u = Urgent;
      Urgent = -1;
      if (!Pieces.contains((size_t)u)) return u;
    }
    for (size_t b = Next; b < Next + Ahead && b * Block < Size; b++)
      if (!Pieces.contains(b)) return (long)b;
    return -1;
  }

  void Work() {
    std::unique_lock lock(Mutex);
    while (true) {
      long block = -1;
      Asked.wait(lock, [&] { return Stop || (block = Wanted()) >= 0; });
      if (Stop) return;
      lock.unlock();
      std::vector<uint8_t> data(std::min(Block, Size - (size_t)block * Block));
      File->Seek(block * (long)Block, Io::Set);
      const bool ok = File->Read(data.data(), (int64_t)data.size()) == (int64_t)data.size();
      lock.lock();
      if (!ok) Broken = true;
      Pieces[(size_t)block] = {std::move(data), ++Clock};
      while (Pieces.size() > Most) {
        auto oldest = Pieces.begin();
        for (auto p = Pieces.begin(); p != Pieces.end(); ++p)
          if (p->second.Used < oldest->second.Used) oldest = p;
        Pieces.erase(oldest);
      }
      Came.notify_all();
    }
  }

  Io::Stream* File;
  size_t Size, Next = 0;
  long Urgent = -1;
  uint64_t Clock = 0;
  std::map<size_t, Piece> Pieces;
  std::mutex Mutex;
  std::condition_variable Asked, Came;
  bool Stop = false, Broken = false;
  std::thread Worker;
};

// The sound as far as it is decoded
class Bink2Sound {
 public:
  Bink2Sound(int channels, int rate) : Channels(channels), Rate(rate) {}

  // waits while enough is there; false when the film is stopped
  bool Put(const int16_t* pcm, size_t count) {
    std::unique_lock lock(Mutex);
    Room.wait(lock, [&] { return Stop || Queue.size() < (size_t)(SoundAhead * Rate) * Channels; });
    if (Stop) return false;
    Queue.insert(Queue.end(), pcm, pcm + count);
    return true;
  }
  void End() {
    std::lock_guard lock(Mutex);
    Done = true;
  }
  void Close() {
    std::lock_guard lock(Mutex);
    Stop = true;
    Room.notify_all();
  }
  bool Ready() {
    std::lock_guard lock(Mutex);
    return Done || Queue.size() >= (size_t)(SoundStart * Rate) * Channels;
  }
  // samples of all channels; silence where the decoder is behind; 0 at the end
  int Get(int16_t* out, int samples) {
    std::lock_guard lock(Mutex);
    const size_t want = (size_t)samples * Channels, n = std::min(want, Queue.size());
    std::copy_n(Queue.begin(), n, out);
    Queue.erase(Queue.begin(), Queue.begin() + (ptrdiff_t)n);
    Room.notify_one();
    if (n == 0 && Done) return 0;
    std::fill(out + n, out + want, (int16_t)0);
    return samples;
  }
  const int Channels, Rate;

 private:
  std::mutex Mutex;
  std::condition_variable Room;
  std::deque<int16_t> Queue;
  bool Done = false, Stop = false;
};

namespace {

class SoundStream : public Audio::AudioStream {
 public:
  explicit SoundStream(std::shared_ptr<Bink2Sound> sound) : Sound(std::move(sound)) {
    ChannelCount = Sound->Channels;
    SampleRate = Sound->Rate;
    BitDepth = 16;
    Duration = LoopEnd = 0x7FFF0000;  // it ends when nothing more comes
  }
  int Read(void* buffer, int samples) override {
    const int n = Sound->Get((int16_t*)buffer, samples);
    if (n == 0) Duration = ReadPosition;
    ReadPosition += n;
    return n;
  }
  void Seek(int) override {}

 private:
  std::shared_ptr<Bink2Sound> Sound;
};

}  // namespace

bool Bink2Player::Detect(Io::Stream* stream) {
  if (stream == nullptr) return false;
  const int64_t pos = stream->Position;
  char magic[3] = {};
  stream->Seek(0, Io::Set);
  const bool ok = stream->Read(magic, 3) == 3 && std::memcmp(magic, "KB2", 3) == 0;
  stream->Seek(pos, Io::Set);
  return ok;
}

Bink2Player::~Bink2Player() { Stop(); }

bool Bink2Player::Play(Io::Stream* stream, bool loop) {
  Stop();
  Name = stream->Meta.FileName;
  DecodeTime = DecodeWorst = 0;
  DecodeCount = DecodeLate = 0;
  DueFrame = 0;
  Subtitles = MovieSubtitles::Open(stream->Meta);
  Source = std::make_shared<Bink2Source>(stream);

  Decoder = bink2_open_callback(&Bink2Source::Read, Source.get(), (unsigned long)Source->Bytes());
  if (!Decoder) {
    ImpLog(LogLevel::Error, LogChannel::Video, "Bink 2: the stream cannot be decoded\n");
    Subtitles.reset();
    Source.reset();
    return false;
  }
  unsigned long current = 0, flags = 0;
  double usf = 0;
  bink2_info_all(Decoder, &current, &Frames, &usf);
  bink2_info_video(Decoder, &Width, &Height, &flags);
  if (usf > 0) FrameSeconds = usf / 1e6;
  Alpha = (flags & BINK2_FLAG_ALPHA) != 0;
  Looping = loop;

  // the sound: a second decoder over the same file, on a thread of its own and somewhat ahead of the picture
  unsigned char trackMask = 0, channels[7] = {}, bitdepth[7] = {};
  unsigned long rates[7] = {};
  bink2_info_audio(Decoder, &trackMask, channels, bitdepth, rates);
  HasAudio = false;
  OwnSound.reset();
  std::string base = Name.substr(Name.find_last_of("/\\") + 1);
  std::ranges::transform(base, base.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; });
  if (const auto own = SoundFiles.find(base); own != SoundFiles.end()) {
    Io::Stream* file = nullptr;
    if (Io::PhysicalFileStream::Create(own->second, &file) == IoError_OK) OwnSound.reset(Audio::AudioStream::Create(file));
    if (!OwnSound) ImpLog(LogLevel::Warning, LogChannel::Video, "The sound {:s} cannot be played\n", own->second);
  }
  if (OwnSound) {
    HasAudio = true;
  } else if ((trackMask & 1) && channels[0] > 0 && rates[0] > 0) {
    SoundDecoder = bink2_open_callback(&Bink2Source::Read, Source.get(), (unsigned long)Source->Bytes());
    if (SoundDecoder) {
      bink2_enable_video(SoundDecoder, 0);
      bink2_enable_audio(SoundDecoder, 0, 1);
      Sound = std::make_shared<Bink2Sound>(channels[0], (int)rates[0]);
      HasAudio = true;
    }
  }
  bink2_enable_audio(Decoder, 0, 0);
  bink2_enable_video(Decoder, 1);

  Texture = Renderer->CreateYUVFrame((float)Width, (float)(Alpha ? Height * 2 : Height));
  Abort = false;
  DecoderDone = false;
  Shown = -1;
  Holding = false;
  Holds = 0;
  Loops = 0;
  Elapsed = 0.0;
  IsPlaying = true;
  Worker = std::thread(&Bink2Player::DecodeLoop, this);
  if (Sound) SoundWorker = std::thread(&Bink2Player::SoundLoop, this);
  ImpLog(LogLevel::Info, LogChannel::Video, "Bink 2: {:d}x{:d}, {:d} frames{}{}\n", Width, Height, Frames,
         Alpha ? ", alpha" : "", HasAudio ? ", audio" : "");
  return true;
}

void Bink2Player::Pack(Frame& out, bool decoded) {
  const size_t w = Width, h = Height, cw = Width / 2, ch = Height / 2;
  const size_t lumaRows = Alpha ? h * 2 : h, chromaRows = Alpha ? ch * 2 : ch;
  out.Y.resize(w * lumaRows);
  out.U.resize(cw * chromaRows);
  out.V.resize(cw * chromaRows);
  // Bink 2 stores full range YUV; the video shader expects the limited range of Rec. 601
  // (written as arithmetic instead of a look into the tables: the compiler makes sixteen pixels at a time of it)
  const auto luma = [](uint8_t* __restrict dst, const uint8_t* __restrict src, int stride, size_t width, size_t rows) {
    for (size_t y = 0; y < rows; y++, src += stride, dst += width)
      for (size_t x = 0; x < width; x++) {
        const uint16_t v = (uint16_t)(src[x] * 219 + 127);
        dst[x] = (uint8_t)(16 + (uint8_t)((uint16_t)(v + 1 + (v >> 8)) >> 8));
      }
  };
  const auto chroma = [](uint8_t* __restrict dst, const uint8_t* __restrict src, int stride, size_t width, size_t rows) {
    for (size_t y = 0; y < rows; y++, src += stride, dst += width)
      for (size_t x = 0; x < width; x++) {
        const uint8_t c = src[x], far = (uint8_t)(c >= 128 ? c - 128 : 128 - c);
        const uint16_t v = (uint16_t)(far * 224 + 127);
        const uint8_t part = (uint8_t)((uint16_t)(v + 1 + (v >> 8)) >> 8);
        dst[x] = (uint8_t)(c >= 128 ? 128 + part : 128 - part);
      }
  };
  const uint8_t* yp = bink2_get_plane(Decoder, BINK2_PLANE_Y);
  const uint8_t* up = bink2_get_plane(Decoder, BINK2_PLANE_U);
  const uint8_t* vp = bink2_get_plane(Decoder, BINK2_PLANE_V);
  if (yp && up && vp) {
    luma(out.Y.data(), yp, bink2_get_stride(Decoder, BINK2_PLANE_Y), w, h);
    chroma(out.U.data(), up, bink2_get_stride(Decoder, BINK2_PLANE_U), cw, ch);
    chroma(out.V.data(), vp, bink2_get_stride(Decoder, BINK2_PLANE_V), cw, ch);
  }
  if (Alpha) {
    // the stacked layout of alpha movies: alpha as luma under the picture, neutral chroma
    const uint8_t* ap = bink2_get_plane(Decoder, BINK2_PLANE_A);
    if (ap && decoded) {
      luma(out.Y.data() + w * h, ap, bink2_get_stride(Decoder, BINK2_PLANE_A), w, h);
    } else {
      // a frame libbink2 cannot decode shows nothing
      std::fill(out.Y.begin() + (ptrdiff_t)(w * h), out.Y.end(), (uint8_t)16);
    }
    std::fill(out.U.begin() + (ptrdiff_t)(cw * ch), out.U.end(), (uint8_t)128);
    std::fill(out.V.begin() + (ptrdiff_t)(cw * ch), out.V.end(), (uint8_t)128);
  }
}

void Bink2Player::DecodeLoop() {
  unsigned long index = 0;   // goes on over the loops
  unsigned long inLoop = 0;  // the frame of the file
  int inRow = 0;             // late ones, one after the other
  uint64_t began = SDL_GetTicksNS();
  char r = bink2_first(Decoder);
  while (!Abort) {
    // every frame must be decoded, but one that is already late is not converted and shown: the picture catches up
    // (but not more than three in a row: a movie that is always late must go on moving)
    const bool late = (long)index + 1 < DueFrame.load(std::memory_order_relaxed) && inLoop + 1 < Frames && inRow < 3;
    inRow = late ? inRow + 1 : 0;
    Frame f;
    if (!late) {
      std::lock_guard lock(QueueMutex);
      if (!Spare.empty()) f = std::move(Spare.back()), Spare.pop_back();
    }
    f.Index = index;
    if (!late) Pack(f, r == BINK2_MORE || r == BINK2_LAST);
    const uint64_t took = SDL_GetTicksNS() - began;
    DecodeTime += took;
    DecodeWorst = std::max(DecodeWorst, took);
    DecodeCount++;
    if (late) DecodeLate++;
    if (!late) {
      std::unique_lock lock(QueueMutex);
      QueueCond.wait(lock, [this] { return Abort || Queue.size() < MaxQueued; });
      if (Abort) break;
      Queue.push_back(std::move(f));
    }
    index++;
    inLoop++;
    if (inLoop >= Frames || r == BINK2_LAST) {
      if (!Looping) break;
      inLoop = 0;
      began = SDL_GetTicksNS();
      r = bink2_first(Decoder);  // looping: the frame numbers go on, the decoder starts over
      began = SDL_GetTicksNS();
      continue;
    }
    began = SDL_GetTicksNS();
    r = bink2_next(Decoder);
  }
  std::lock_guard lock(QueueMutex);
  DecoderDone = true;
}

void Bink2Player::SoundLoop() {
  char r = bink2_first(SoundDecoder);
  while (!Abort && (r == BINK2_MORE || r == BINK2_LAST)) {
    const unsigned char* p = bink2_get_audio(SoundDecoder, 0);
    const unsigned long size = bink2_get_audio_size(SoundDecoder, 0);
    if (p && size && !Sound->Put((const int16_t*)p, size / 2)) return;
    if (r == BINK2_LAST) {
      if (!Looping) break;
      r = bink2_first(SoundDecoder);
    } else {
      r = bink2_next(SoundDecoder);
    }
  }
  Sound->End();
}

// the movie time: frame time, kept in step with the sound while it plays (a sound track can end before the picture,
// its position then goes back to 0)
double Bink2Player::Clock() const { return Elapsed; }

void Bink2Player::Update(float dt) {
  if (!IsPlaying) return;
  if (AudioOut) AudioOut->Update(dt);
  if (Shown >= 0 && !Holding) {
    Elapsed += dt;
    if (HasAudio && AudioOut && !Looping && AudioOut->GetState() == Audio::ACS_Playing) {
      const double heard = AudioOut->PositionInSeconds();
      if (heard > 0.0) Elapsed = heard;
    }
  }
  const long due = Shown < 0 ? 0 : (long)(Clock() / FrameSeconds);
  DueFrame.store(due, std::memory_order_relaxed);

  // a machine that cannot keep up: the sound and the clock wait until the picture has caught up
  bool over;
  {
    std::lock_guard lock(QueueMutex);
    over = DecoderDone;
  }
  const bool hold = Shown >= 0 && !over && (Holding ? due - Shown > 1 : (double)(due - Shown) * FrameSeconds > MaxLag);
  if (hold != Holding) {
    Holding = hold;
    if (hold) Holds++;
    if (AudioOut) hold ? AudioOut->Pause() : AudioOut->Resume();
  }

  // the sound starts with the first picture: that one waits for it
  const bool starting = Shown < 0 && HasAudio && !AudioOut;
  if (starting && Sound && !Sound->Ready()) return;

  // take the newest frame that is due
  std::optional<Frame> next;
  bool done = false;
  {
    std::lock_guard lock(QueueMutex);
    while (!Queue.empty() && (long)Queue.front().Index <= due) {
      if (next) Spare.push_back(std::move(*next));
      next = std::move(Queue.front());
      Queue.pop_front();
    }
    done = DecoderDone && Queue.empty();
  }
  QueueCond.notify_one();
  if (next) {
    Texture->Submit(next->Y.data(), next->U.data(), next->V.data());
    Shown = (long)next->Index;
    {
      std::lock_guard lock(QueueMutex);  // its memory serves for a later frame
      if (Spare.size() < MaxQueued) Spare.push_back(std::move(*next));
    }
    if (starting) {
      AudioOut = Audio::AudioChannel::Create(Audio::AC_SSE3, Audio::ACG_Movie);
      if (OwnSound)
        AudioOut->Play(std::move(OwnSound), Looping, 0.0f);
      else
        AudioOut->Play(std::make_unique<SoundStream>(Sound), Looping, 0.0f);
      AudioOut->Update(0.0f);
    }
  }
  // the subtitles of the picture that is shown (looping, the time goes on)
  if (Subtitles && Shown >= 0) Subtitles->Update((double)Shown * FrameSeconds);
  if (done && !next && (Shown < 0 || Clock() >= (double)(Shown + 1) * FrameSeconds)) Stop();
}

void Bink2Player::Render(float videoAlpha) {
  if (!IsPlaying || Shown < 0 || !Texture) return;
  Renderer->DrawVideoTexture(*Texture, RectF(0.0f, 0.0f, Profile::Game::DesignWidth, Profile::Game::DesignHeight),
                             glm::vec4(1.0f, 1.0f, 1.0f, videoAlpha), Alpha);
  if (Subtitles) Subtitles->Render(videoAlpha);
}

void Bink2Player::ReinitAudio() {
  if (AudioOut) AudioOut->Reinit();
}

void Bink2Player::Stop() {
  {
    std::lock_guard lock(QueueMutex);
    Abort = true;
  }
  if (Source) Source->Close();
  if (Sound) Sound->Close();
  if (SoundWorker.joinable()) SoundWorker.join();
  if (Worker.joinable()) {
    QueueCond.notify_all();
    Worker.join();
    if (DecodeCount > 0)
      ImpLog(LogLevel::Warning, LogChannel::Video, "Movie {:s} {:d}x{:d}: {:d} frames, {:.1f} ms each (longest {:.1f}), {:d} left out, sound held {:d} times\n",
             Name, Width, Height, DecodeCount, (double)DecodeTime / 1e6 / (double)DecodeCount, (double)DecodeWorst / 1e6,
             DecodeLate, Holds);
  }
  Queue.clear();
  Spare.clear();
  if (AudioOut) {
    AudioOut->Stop(0.0f);
    AudioOut.reset();
  }
  if (Decoder) {
    bink2_close(Decoder);
    Decoder = nullptr;
  }
  if (Texture) {
    Texture->Release();
    Texture = nullptr;
  }
  if (SoundDecoder) {
    bink2_close(SoundDecoder);
    SoundDecoder = nullptr;
  }
  Subtitles.reset();
  Sound.reset();
  OwnSound.reset();
  Source.reset();
  IsPlaying = false;
  HasAudio = false;
}

}  // namespace Video
}  // namespace Impacto
