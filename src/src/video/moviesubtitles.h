#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../io/filemeta.h"
#include "../spritesheet.h"

namespace Impacto {
namespace Video {

// Subtitles (.ass) over the game's Bink movies, as patches bring them. libass works on a thread of its own: the fonts
// of a patch can have 50 MB, and a song's words with their lights cost more than a frame has time for. The screen gets
// the newest picture that is done.
class MovieSubtitles {
 public:
  // loads the fonts, in the background, so that the first movie need not wait for them
  static void Prepare();
  // nothing when the movie has none
  static std::unique_ptr<MovieSubtitles> Open(const Io::FileMeta& movie);
  ~MovieSubtitles();

  void Update(double seconds);  // the time in the movie
  void Render(float alpha);

 private:
  struct Shown {
    uint32_t Texture;
    float X, Y, Width, Height;
  };
  std::vector<Shown> Bands;
};

}  // namespace Video
}  // namespace Impacto
