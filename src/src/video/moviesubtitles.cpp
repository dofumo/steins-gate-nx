#include "moviesubtitles.h"

#include "../impacto.h"
#include "../log.h"
#include "../profile/game.h"
#include "../profile/subtitle.h"

#ifndef IMPACTO_DISABLE_LIBASS

#include <ass/ass.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>

#include "../renderer/renderer.h"
#include "../texture/texture.h"

namespace Impacto {
namespace Video {

namespace {

// a part of the screen with everything that touches in it, premultiplied RGBA
struct Band {
  int X, Y, Width, Height;
  std::vector<uint8_t> Pixels;
};

class Painter {
 public:
  ~Painter() {
    {
      std::lock_guard lock(Mutex);
      Quit = true;
    }
    Cond.notify_all();
    if (Worker.joinable()) Worker.join();
  }
  void Start() {
    if (!Worker.joinable()) Worker = std::thread([this] { Work(); });
  }
  void Open(std::vector<std::string> files) {
    Start();
    std::lock_guard lock(Mutex);
    Files = std::move(files);
    Fresh = true;
    Wanted = -1;
    Done.reset();
    Cond.notify_all();
  }
  void Close() { Open({}); }
  std::optional<std::vector<Band>> Next(long long ms) {
    std::lock_guard lock(Mutex);
    if (ms != Wanted) Wanted = ms, Cond.notify_all();
    return std::exchange(Done, std::nullopt);
  }

 private:
  static std::vector<char> ReadFile(const std::string& path) {
    std::vector<char> data;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
      std::fseek(f, 0, SEEK_END);
      const long size = std::ftell(f);
      std::fseek(f, 0, SEEK_SET);
      if (size > 0) data.resize((size_t)size);
      if (std::fread(data.data(), 1, data.size(), f) != data.size()) data.clear();
      std::fclose(f);
    }
    return data;
  }

  static void Message(int level, const char* format, va_list args, void*) {
    if (level > 2) return;
    char text[400];
    std::vsnprintf(text, sizeof text, format, args);
    ImpLog(LogLevel::Warning, LogChannel::Subtitle, "libass: {:s}\n", text);
  }

  // where a subtitle asks for a font that neither the patch nor the machine has (Windows' own ones mostly)
  static std::string Substitute(const std::vector<std::string>& dirs) {
    std::string any;
    std::error_code ec;
    for (const auto& dir : dirs)
      for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        std::string name = entry.path().filename().string(), lower = name;
        std::ranges::transform(lower, lower.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; });
        if (!lower.ends_with(".ttf") && !lower.ends_with(".otf")) continue;
        for (const char* good : {"arial", "roboto", "noto", "dejavu", "liberation", "open"})
          if (lower.starts_with(good) && lower.find("bold") == lower.npos && lower.find("ital") == lower.npos)
            return dir + "/" + name;
        if (any.empty()) any = dir + "/" + name;
      }
    return any;
  }

  // What touches (or nearly) goes together; `rows`: whatever overlaps in height does
  static std::vector<Band> Parts(const ASS_Image* images, bool rows) {
    std::vector<Band> bands;
    for (const ASS_Image* i = images; i; i = i->next) {
      if (i->w <= 0 || i->h <= 0 || (i->color & 0xFF) == 0xFF) continue;
      Band b{i->dst_x, i->dst_y, i->w, i->h, {}};
      for (size_t k = 0; k < bands.size();) {
        Band& o = bands[k];
        if (o.Y > b.Y + b.Height + 8 || b.Y > o.Y + o.Height + 8 ||
            (!rows && (o.X > b.X + b.Width + 40 || b.X > o.X + o.Width + 40))) {
          k++;
          continue;
        }
        const int right = std::max(b.X + b.Width, o.X + o.Width), bottom = std::max(b.Y + b.Height, o.Y + o.Height);
        b.X = std::min(b.X, o.X), b.Y = std::min(b.Y, o.Y);
        b.Width = right - b.X, b.Height = bottom - b.Y;
        bands.erase(bands.begin() + (ptrdiff_t)k);
        k = 0;
      }
      bands.push_back(std::move(b));
    }
    return bands;
  }

  static std::vector<Band> Paint(const ASS_Image* images) {
    std::vector<Band> bands = Parts(images, false);
    if (bands.size() > 12) bands = Parts(images, true);
    for (Band& b : bands) b.Pixels.assign((size_t)b.Width * b.Height * 4, 0);
    for (const ASS_Image* i = images; i; i = i->next) {
      if (i->w <= 0 || i->h <= 0 || (i->color & 0xFF) == 0xFF) continue;
      const auto b = std::ranges::find_if(
          bands, [&](const Band& o) {
            return i->dst_y >= o.Y && i->dst_y + i->h <= o.Y + o.Height && i->dst_x >= o.X && i->dst_x + i->w <= o.X + o.Width;
          });
      if (b == bands.end()) continue;
      const uint32_t color[4] = {i->color >> 24, (i->color >> 16) & 0xFF, (i->color >> 8) & 0xFF, 255};
      const uint32_t opacity = 255 - (i->color & 0xFF);
      for (int y = 0; y < i->h; y++) {
        const uint8_t* src = i->bitmap + (ptrdiff_t)y * i->stride;
        uint8_t* dst = b->Pixels.data() + ((size_t)(i->dst_y - b->Y + y) * b->Width + (i->dst_x - b->X)) * 4;
        for (int x = 0; x < i->w; x++, dst += 4) {
          if (!src[x]) continue;
          const uint32_t a = src[x] * opacity;  // of 255 * 255
          for (int c = 0; c < 4; c++) dst[c] = (uint8_t)((color[c] * a + dst[c] * (65025 - a) + 32512) / 65025);
        }
      }
    }
    return bands;
  }

  void Work() {
    const uint64_t began = SDL_GetTicksNS();
    ASS_Library* library = ass_library_init();
    if (!library) return;
    ass_set_message_cb(library, &Painter::Message, nullptr);
    ass_set_extract_fonts(library, 1);
    const auto& dirs = Profile::Subtitle::SubtitleFontsDir;
    for (const auto& dir : dirs) ass_set_fonts_dir(library, dir.c_str());
    ASS_Renderer* renderer = ass_renderer_init(library);
    const int width = (int)Profile::Game::DesignWidth, height = (int)Profile::Game::DesignHeight;
    if (renderer) {
      ass_set_storage_size(renderer, width, height);
      ass_set_frame_size(renderer, width, height);
      const std::string font = Substitute(dirs);
      ass_set_fonts(renderer, font.empty() ? nullptr : font.c_str(), "sans-serif", ASS_FONTPROVIDER_AUTODETECT, nullptr, 0);
      ImpLog(LogLevel::Info, LogChannel::Subtitle, "Subtitles: fonts ready after {:.1f} s, \"{:s}\" for missing ones\n",
             (double)(SDL_GetTicksNS() - began) / 1e9, font);
    }
    std::vector<ASS_Track*> tracks;
    long long shown = -1;
    bool first = true;  // of a movie: draw it, whatever libass drew before
    int count = 0;
    uint64_t time = 0, worst = 0;
    std::unique_lock lock(Mutex);
    while (renderer) {
      Cond.wait(lock, [&] { return Quit || Fresh || (Wanted != shown && !tracks.empty()); });
      if (Quit) break;
      if (Fresh) {
        Fresh = false;
        shown = -1;
        const auto files = Files;
        lock.unlock();
        if (count > 0)
          ImpLog(LogLevel::Warning, LogChannel::Subtitle, "Subtitles: {:d} pictures, {:.1f} ms each (longest {:.1f})\n",
                 count, (double)time / 1e6 / count, (double)worst / 1e6);
        count = 0, time = worst = 0;
        for (ASS_Track* t : tracks) ass_free_track(t);
        tracks.clear();
        for (const auto& file : files) {
          std::vector<char> text = ReadFile(file);
          ASS_Track* t = text.empty() ? nullptr : ass_read_memory(library, text.data(), text.size(), nullptr);
          if (t) tracks.push_back(t);
          else ImpLog(LogLevel::Warning, LogChannel::Subtitle, "Subtitles: {:s} cannot be read\n", file);
        }
        // the first letter of a font takes a while (some have 20 MB): before its line is due, not when it is
        for (ASS_Track* t : tracks) {
          std::vector<int> met;
          for (int e = 0; e < t->n_events && met.size() < 8; e++) {
            if (std::ranges::find(met, t->events[e].Style) != met.end()) continue;
            met.push_back(t->events[e].Style);
            {
              std::lock_guard check(Mutex);
              if (Fresh || Quit) break;
            }
            ass_render_frame(renderer, t, t->events[e].Start + t->events[e].Duration / 2, nullptr);
          }
        }
        first = true;
        lock.lock();
        continue;
      }
      const long long now = shown = Wanted;
      if (now < 0) continue;
      lock.unlock();
      const uint64_t start = SDL_GetTicksNS();
      std::vector<Band> all;
      int changed = 0;
      for (ASS_Track* t : tracks) {
        int change = 0;
        const ASS_Image* images = ass_render_frame(renderer, t, now, &change);
        if (tracks.size() == 1 && !change && !first) break;
        changed = 1;
        for (Band& b : Paint(images)) all.push_back(std::move(b));
      }
      first = false;
      const uint64_t took = SDL_GetTicksNS() - start;
      count++, time += took, worst = std::max(worst, took);
      lock.lock();
      if (changed && !Fresh) Done = std::move(all);
    }
    lock.unlock();
    for (ASS_Track* t : tracks) ass_free_track(t);
    if (renderer) ass_renderer_done(renderer);
    ass_library_done(library);
  }

  std::mutex Mutex;
  std::condition_variable Cond;
  std::vector<std::string> Files;
  bool Fresh = false, Quit = false;
  long long Wanted = -1;
  std::optional<std::vector<Band>> Done;
  std::thread Worker;
};

Painter Paints;

}  // namespace

void MovieSubtitles::Prepare() {
  if (!Profile::Subtitle::SubtitleMappings.empty()) Paints.Start();
}

std::unique_ptr<MovieSubtitles> MovieSubtitles::Open(const Io::FileMeta& movie) {
  using namespace Profile::Subtitle;
  const auto mount = SubtitleMappings.find(movie.ArchiveMountPoint);
  if (mount == SubtitleMappings.end()) return nullptr;
  auto found = mount->second.find(movie.FileName);
  if (found == mount->second.end()) found = mount->second.find(movie.Id);
  if (found == mount->second.end()) return nullptr;
  std::vector<std::string> files;
  for (const auto& track : found->second)
    if (track.Path && track.Type == SubtitleType::Ass) files.push_back(*track.Path);
  if (files.empty()) return nullptr;
  Paints.Open(std::move(files));
  return std::make_unique<MovieSubtitles>();
}

MovieSubtitles::~MovieSubtitles() {
  Paints.Close();
  for (const Shown& b : Bands) Renderer->FreeTexture(b.Texture);
}

void MovieSubtitles::Update(double seconds) {
  auto next = Paints.Next((long long)(seconds * 1000.0));
  if (!next) return;
  for (const Shown& b : Bands) Renderer->FreeTexture(b.Texture);
  Bands.clear();
  for (Band& b : *next) {
    Texture t;
    t.Width = b.Width, t.Height = b.Height, t.Format = TexFmt_RGBA;
    t.Buffer = std::move(b.Pixels);
    Bands.push_back({t.Submit(), (float)b.X, (float)b.Y, (float)b.Width, (float)b.Height});
  }
}

void MovieSubtitles::Render(float alpha) {
  if (Bands.empty()) return;
  Renderer->SetBlendMode(RendererBlendMode::Premultiplied);
  for (const Shown& b : Bands) {
    SpriteSheet sheet{b.Width, b.Height};
    sheet.Texture = b.Texture;
    Renderer->DrawSprite(Sprite{sheet, 0, 0, b.Width, b.Height}, glm::vec2{b.X, b.Y}, glm::vec4(alpha));
  }
  Renderer->SetBlendMode(RendererBlendMode::Normal);
}

}  // namespace Video
}  // namespace Impacto

#else

namespace Impacto::Video {
void MovieSubtitles::Prepare() {}
std::unique_ptr<MovieSubtitles> MovieSubtitles::Open(const Io::FileMeta&) { return nullptr; }
MovieSubtitles::~MovieSubtitles() = default;
void MovieSubtitles::Update(double) {}
void MovieSubtitles::Render(float) {}
}  // namespace Impacto::Video

#endif
