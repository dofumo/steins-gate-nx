#pragma once

#include "audiocommon.h"
#include "../impacto.h"
#include "../io/stream.h"

#include <memory>
#include <string>
#include <vector>

namespace Impacto {
namespace Audio {

class AudioStream {
 public:
  virtual ~AudioStream() {
    if (BaseStream) delete BaseStream;
  }

  static AudioStream* Create(Io::Stream* stream);

  // Returns number of samples read
  virtual int Read(void* buffer, int samples) = 0;
  virtual void Seek(int samples) = 0;

  // A sound that is opened and decoded by a thread of its own, some way ahead of the playback: opening a file on a
  // memory card takes long enough to be seen. id < 0: by name.
  static std::unique_ptr<AudioStream> InBackground(std::string mountpoint, std::string fileName, int64_t id, bool loop);
  static void EndBackground();
  enum class Readiness { Waiting, Ready, Failed };
  // Before Ready the format and the length are not known. Asked by the channel in every frame.
  virtual Readiness Poll() { return Readiness::Ready; }
  // Whether Read gives something now
  virtual bool HasData() const { return true; }

  const Io::Stream* GetBaseStream() const { return BaseStream; }

  int BytesPerSample() const { return (BitDepth / 8) * ChannelCount; }

  int ChannelCount;
  int SampleRate;
  int BitDepth;

  int LoopStart = 0;
  int LoopEnd = 0;
  // negative indicates no fixed length
  int Duration = -1;
  int ReadPosition = 0;

 protected:
  using AudioStreamCreator = auto (*)(Io::Stream* stream) -> AudioStream*;
  static bool AddAudioStreamCreator(AudioStreamCreator c);

  AudioStream() {};

  Io::Stream* BaseStream = 0;

 private:
  static std::vector<AudioStreamCreator>& GetRegistry();
};

}  // namespace Audio
}  // namespace Impacto