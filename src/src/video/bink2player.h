#pragma once
#include <string>

// Bink 2 (KB2*) movies, decoded with libbink2: FFmpeg has no Bink 2 decoder. FFmpegPlayer hands such a stream to
// this player and forwards its calls.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "../audio/audiochannel.h"
#include "../io/stream.h"
#include "../renderer/yuvframe.h"
#include "moviesubtitles.h"

struct bink2_t;

#include <string>
#include <unordered_map>

namespace Impacto {
namespace Video {

// movies whose sound comes from a file of its own (lower case movie name: path), as some patches have it
inline std::unordered_map<std::string, std::string> SoundFiles;

class Bink2Player {
 public:
  ~Bink2Player();

  // the stream starts with "KB2" (its position is kept)
  static bool Detect(Io::Stream* stream);

  // takes the stream; false when it cannot be decoded
  bool Play(Io::Stream* stream, bool loop);
  void Stop();
  void Update(float dt);
  void Render(float videoAlpha);
  void ReinitAudio();

  bool Playing() const { return IsPlaying; }
  // the frame on screen, -1 before the first one
  long ShownFrame() const { return Shown; }
  unsigned long FrameCount() const { return Frames; }

 private:
  struct Frame {
    unsigned long Index = 0;
    std::vector<uint8_t> Y, U, V;  // tightly packed; with alpha the alpha rows follow Y (stacked layout)
  };

  void DecodeLoop();
  void SoundLoop();
  void Pack(Frame& out, bool decoded);
  double Clock() const;

  std::shared_ptr<class Bink2Source> Source;
  bink2_t* Decoder = nullptr;       // the picture; only the decoding thread uses it
  bink2_t* SoundDecoder = nullptr;  // the sound; only its own thread uses it
  std::shared_ptr<class Bink2Sound> Sound;
  std::thread SoundWorker;
  unsigned long Width = 0, Height = 0, Frames = 0;
  double FrameSeconds = 1.0 / 30.0;
  bool Alpha = false, Looping = false, IsPlaying = false;

  std::deque<Frame> Queue;
  std::vector<Frame> Spare;  // shown ones, for their memory; guarded by QueueMutex
  std::mutex QueueMutex;
  std::condition_variable QueueCond;
  std::thread Worker;
  std::atomic<long> DueFrame{0};
  // for the log: what decoding costs on this machine
  std::string Name;
  uint64_t DecodeTime = 0, DecodeWorst = 0;
  int DecodeCount = 0, DecodeLate = 0;
  std::atomic<bool> Abort{false};
  bool DecoderDone = false;  // guarded by QueueMutex

  YUVFrame* Texture = nullptr;
  long Shown = -1;
  bool Holding = false;  // the sound waits for the picture
  int Holds = 0;
  unsigned long Loops = 0;  // looping: how often the movie restarted

  std::unique_ptr<Audio::AudioChannel> AudioOut;
  std::unique_ptr<Audio::AudioStream> OwnSound;  // from SoundFiles
  std::unique_ptr<MovieSubtitles> Subtitles;
  bool HasAudio = false;
  double Elapsed = 0.0;  // the clock without audio
};

}  // namespace Video
}  // namespace Impacto
