#include <map>
#include "audiochannel.h"
#include "audiostream.h"

#ifndef IMPACTO_DISABLE_OPENAL
#include "openal/openalaudiochannel.h"
#endif

#include "../io/stream.h"
#include "../io/vfs.h"
#include "../userconfig.h"
#include "../log.h"
#include "../profile/game.h"

namespace Impacto {
namespace Audio {

std::unique_ptr<AudioChannel> AudioChannel::Create(
    AudioChannelId channelId, AudioChannelGroup channelGroup) {
  switch (UserConfig::AdvancedSettings.ActiveAudioBackend) {
#ifndef IMPACTO_DISABLE_OPENAL
    case AudioBackendType::OpenAL: {
      return std::make_unique<OpenAL::OpenALAudioChannel>(channelId,
                                                          channelGroup);
    } break;
#endif
    case AudioBackendType::None:
    default:
      return std::make_unique<EmptyAudioChannel>(channelId, channelGroup);
  }
}

void AudioChannel::Play(std::string const& mountpoint,
                        std::string const& fileName, bool loop,
                        float fadeInDuration) {
  Play(AudioStream::InBackground(mountpoint, fileName, -1, loop), loop, fadeInDuration);
}

void AudioChannel::Play(std::string const& mountpoint, uint32_t fileId,
                        bool loop, float fadeInDuration) {
  if (mountpoint == "sysse") {  // STEINS;GATE for PC has no menu sounds: nothing to report every time
    static const bool present = [] {
      std::map<uint32_t, std::string> files;
      return Io::VfsListFiles("sysse", files) == IoError_OK;
    }();
    if (!present) return;
  }
  Play(AudioStream::InBackground(mountpoint, "", fileId, loop), loop, fadeInDuration);
}

float AudioChannel::DurationInSeconds() const {
  if (!Stream || Preparing()) return 0;
  return (float)Stream->Duration / (float)Stream->SampleRate;
}

}  // namespace Audio
}  // namespace Impacto