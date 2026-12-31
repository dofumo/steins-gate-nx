#include "sprites.h"
#include "profile_internal.h"
#include "../io/assetpath.h"
#include "../log.h"
#include "../renderer/renderer.h"
#include "../texture/texture.h"
#include <algorithm>
#include <cstdlib>
#include <future>
#include <map>
#include <optional>

namespace Impacto {
namespace Profile {

static Texture LoadTexture(Io::Stream* stream, std::string name) {
  Texture texture{};
  if (!texture.Load(stream)) {
    ImpLog(LogLevel::Error, LogChannel::Profile,
           "Spritesheet {:s} texture could not be imported, using fallback\n",
           name);
    texture.LoadCheckerboard();
  }

  delete stream;

  return texture;
}

// Optional per sheet: Overlay = { Path, X, Y, Rects = { { X, Y, Width, Height, Check = {8 numbers} }, ... } }
// A picture laid over the sheet with its corner at X, Y. With Rects only those places change: each is cleared to the
// colour just above it first, and only if its brightness (a 4 x 2 grid) is the one noted for the original sheet, so
// that a translation with another layout keeps its own. Used for the console's buttons in place of keyboard keys.
// Original = the game's own sheet: where the brightness is another one, the key is looked for in the same row by its
// drawing there, because translations move the same keys along with longer or shorter words.
// LastWord: the place is the last word of the strip X .. X + Width ("Press Enter"), wherever it starts.
// FromX, FromY: where in the overlay's picture the drawing for a place is, if not at the same place.
struct SheetOverlay {
  struct Rect {
    int X, Y, Width, Height;
    std::vector<float> Check;
    int FromX = -1, FromY = -1;
    bool LastWord = false;
  };
  Io::AssetPath Path;
  std::optional<Io::AssetPath> Original;
  int X = 0, Y = 0;
  std::vector<Rect> Rects;
};

static void ApplyOverlay(Texture& sheet, SheetOverlay const& overlay, std::string const& name) {
  Io::Stream* stream;
  Io::AssetPath path = overlay.Path;
  if (sheet.Format == TexFmt_RGB) {
    std::vector<uint8_t> rgba((size_t)sheet.Width * sheet.Height * 4, 255);
    for (size_t i = 0; i < (size_t)sheet.Width * sheet.Height; i++) std::copy_n(&sheet.Buffer[i * 3], 3, &rgba[i * 4]);
    sheet.Buffer = std::move(rgba);
    sheet.Format = TexFmt_RGBA;
  }
  if (sheet.Format != TexFmt_RGBA || path.Open(&stream) != IoError_OK) return;
  Texture top = LoadTexture(stream, name + " overlay");
  if (top.Format != TexFmt_RGBA) return;
  const auto at = [&sheet](int x, int y) { return sheet.Buffer.data() + ((size_t)y * sheet.Width + x) * 4; };
  // the overlay's picture with its corner at left, top over the place x0, y0, w, h of the sheet
  const auto blend = [&](int x0, int y0, int w, int h, int left, int topY) {
    for (int y = std::max(y0, 0); y < std::min({y0 + h, sheet.Height, topY + top.Height}); y++)
      for (int x = std::max(x0, 0); x < std::min({x0 + w, sheet.Width, left + top.Width}); x++) {
        if (x < left || y < topY) continue;
        const uint8_t* s = top.Buffer.data() + ((size_t)(y - topY) * top.Width + (x - left)) * 4;
        uint8_t* d = at(x, y);
        const int a = s[3], da = d[3], oa = a + da * (255 - a) / 255;
        if (oa == 0) continue;
        for (int c = 0; c < 3; c++) d[c] = (uint8_t)((s[c] * a + d[c] * da * (255 - a) / 255) / oa);
        d[3] = (uint8_t)oa;
      }
  };
  if (overlay.Rects.empty()) return blend(overlay.X, overlay.Y, top.Width, top.Height, overlay.X, overlay.Y);
  std::optional<Texture> original;
  const auto light = [](const uint8_t* p) { return (p[0] * 0.299f + p[1] * 0.587f + p[2] * 0.114f) * p[3] / 255.0f; };
  // where the drawing at r in the original sheet is now: the same row, two pixels up or down
  const auto look = [&](SheetOverlay::Rect const& r) -> std::optional<glm::ivec2> {
    if (!overlay.Original) return std::nullopt;
    if (!original) {
      Io::Stream* file;
      Io::AssetPath from = *overlay.Original;
      original.emplace();
      if (from.Open(&file) == IoError_OK) original = LoadTexture(file, name + " original");
    }
    Texture const& o = *original;
    if (o.Format != TexFmt_RGBA || o.Width != sheet.Width || o.Height != sheet.Height) return std::nullopt;
    // the middle of the place, without what is at its edges
    const int inX = 4, inY = 5, w = r.Width - 2 * inX, h = r.Height - 2 * inY;
    std::vector<float> key;
    for (int y = 0; y < h; y += 2)
      for (int x = 0; x < w; x++) key.push_back(light(o.Buffer.data() + ((size_t)(r.Y + inY + y) * o.Width + r.X + inX + x) * 4));
    float best = 20.0f * key.size();  // (on average, of 255)
    std::optional<glm::ivec2> found;
    for (int dy = -2; dy <= 2; dy++)
      for (int x0 = 1; x0 + r.Width < sheet.Width; x0++) {
        float sum = 0;
        size_t k = 0;
        for (int y = 0; y < h && sum < best; y += 2) {
          const uint8_t* p = at(x0 + inX, r.Y + dy + inY + y);
          for (int x = 0; x < w; x++, p += 4) sum += std::abs(light(p) - key[k++]);
        }
        // (the same key can stand in the row twice, in two strips: the nearer one)
        if (sum < best && (!found || sum < best * 0.7f || std::abs(x0 - r.X) < std::abs(found->x - r.X))) {
          best = sum;
          found = glm::ivec2(x0, r.Y + dy);
        }
      }
    return found;
  };
  const auto lastWord = [&](SheetOverlay::Rect const& r) -> std::optional<SheetOverlay::Rect> {
    int end = -1, start = -1, gap = 0;
    for (int x = r.X + r.Width - 1; x >= r.X; x--) {
      float most = 0;
      for (int y = r.Y; y < r.Y + r.Height; y++) most = std::max(most, light(at(x, y)));
      if (most > 110.0f) {
        if (end < 0) end = x;
        start = x;
        gap = 0;
      } else if (end >= 0 && ++gap > 8) {
        break;
      }
    }
    if (end < 0 || start <= r.X || end - start < 60 || end - start > 140) return std::nullopt;
    SheetOverlay::Rect word = r;
    word.X = start - 3;
    word.Width = end - start + 7;
    return word;
  };
  int placed = 0;
  for (auto r : overlay.Rects) {
    const int fromX = r.FromX >= 0 ? r.FromX : r.X - overlay.X, fromY = r.FromY >= 0 ? r.FromY : r.Y - overlay.Y;
    if (r.X < 1 || r.Y < 1 || r.X + r.Width > sheet.Width || r.Y + r.Height > sheet.Height) continue;
    bool same = true;
    for (size_t i = 0; i < r.Check.size() && i < 8; i++) {
      const int cx = r.X + (int)(i % 4) * r.Width / 4, cy = r.Y + (int)(i / 4) * r.Height / 2;
      double sum = 0;
      int n = 0;
      for (int y = cy; y < cy + r.Height / 2; y++)
        for (int x = cx; x < cx + r.Width / 4; x++, n++) {
          const uint8_t* p = at(x, y);
          sum += (p[0] * 0.299 + p[1] * 0.587 + p[2] * 0.114) * p[3] / 255.0;
        }
      if (std::abs(sum / std::max(n, 1) - r.Check[i]) > 40.0) same = false;
    }
    if (r.LastWord) {
      const auto word = lastWord(r);
      if (!word) continue;
      r = *word;
      // the strip fades out to its sides: every column takes the colour at its top
      for (int x = r.X; x < r.X + r.Width; x++)
        for (int y = r.Y; y < r.Y + r.Height; y++) std::copy_n(at(x, r.Y - 1), 4, at(x, y));
      blend(r.X, r.Y, r.Width, r.Height, r.X - fromX, r.Y - fromY);
      placed++;
      continue;
    }
    if (const auto found = look(r)) {
      r.X = found->x;
      r.Y = found->y;
    } else if (!same || overlay.Original) {
      continue;
    }
    uint8_t background[4];
    std::copy_n(at(r.X + r.Width / 2, r.Y - 1), 4, background);
    for (int y = r.Y; y < r.Y + r.Height; y++)
      for (int x = r.X; x < r.X + r.Width; x++) std::copy_n(background, 4, at(x, y));
    blend(r.X, r.Y, r.Width, r.Height, r.X - fromX, r.Y - fromY);
    placed++;
  }
  ImpLog(LogLevel::Info, LogChannel::Profile, "{:s}: {:d} of {:d} button places\n", name, placed, overlay.Rects.size());
}

void LoadSpritesheets() {
  EnsurePushMemberOfType("SpriteSheets", LUA_TTABLE);

  std::vector<std::tuple<std::string, std::future<Texture>>> futures;
  struct InkProbe {
    int CellSize = 0, Columns = 0;
    std::vector<float> Cells;
  };
  ankerl::unordered_dense::map<std::string, InkProbe> inkProbes;
  // Letter widths taken from the letters themselves, for patches that redraw the font inside the game's own archive
  struct InkMeasure {
    int CellSize = 0, Columns = 0, FirstWide = 0, MaxLeft = 0, MaxRight = 0, Pad = 0;
    std::vector<float> Keep;  // pairs: cell, right edge of the original's drawing (then its listed width stands)
  };
  ankerl::unordered_dense::map<std::string, InkMeasure> inkMeasures;
  std::map<std::string, SheetOverlay> overlays;

  PushInitialIndex();
  while (PushNextTableElement() != 0) {
    std::string name(EnsureGetKey<std::string>());

    SpriteSheet& sheet = SpriteSheets[name];
    sheet.DesignWidth = EnsureGetMember<float>("DesignWidth");
    sheet.DesignHeight = EnsureGetMember<float>("DesignHeight");
    sheet.ScriptHandled = TryGetMember<bool>("ScriptHandled") == true;
    sheet.Path = EnsureGetMember<Io::AssetPath>("Path");
    // Some data sets replace a font's glyphs with ones drawn differently (a
    // translation's full-width punctuation in place of a proportional one);
    // the probe finds out which of the listed cells hold centred ink.
    if (TryPushMember("CentredInkProbe")) {
      InkProbe probe;
      probe.CellSize = EnsureGetMember<int>("CellSize");
      probe.Columns = EnsureGetMember<int>("Columns");
      TryGetMember("Cells", probe.Cells);
      inkProbes[name] = probe;
      Pop();
    }

    if (TryPushMember("InkWidths")) {
      InkMeasure m;
      m.CellSize = EnsureGetMember<int>("CellSize");
      m.Columns = EnsureGetMember<int>("Columns");
      m.FirstWide = EnsureGetMember<int>("FirstWide");
      m.MaxLeft = EnsureGetMember<int>("MaxLeft");
      m.MaxRight = EnsureGetMember<int>("MaxRight");
      m.Pad = EnsureGetMember<int>("Pad");
      TryGetMember("Keep", m.Keep);
      inkMeasures[name] = m;
      Pop();
    }

    if (TryPushMember("Overlay")) {
      SheetOverlay overlay;
      overlay.Path = EnsureGetMember<Io::AssetPath>("Path");
      overlay.X = EnsureGetMember<int>("X");
      overlay.Y = EnsureGetMember<int>("Y");
      overlay.Original = TryGetMember<Io::AssetPath>("Original");
      if (TryPushMember("Rects")) {
        ForEachProfileArray([&overlay](size_t) {
          SheetOverlay::Rect r{EnsureGetMember<int>("X"), EnsureGetMember<int>("Y"), EnsureGetMember<int>("Width"),
                               EnsureGetMember<int>("Height"), {}};
          TryGetMember("Check", r.Check);
          r.FromX = TryGetMember<int>("FromX").value_or(-1);
          r.FromY = TryGetMember<int>("FromY").value_or(-1);
          r.LastWord = TryGetMember<bool>("LastWord").value_or(false);
          overlay.Rects.push_back(std::move(r));
        });
        Pop();
      }
      overlays.emplace(name, std::move(overlay));
      Pop();
    }

    if (sheet.ScriptHandled) {
      sheet.Texture = Renderer->MapSpriteSheet(sheet);
    } else {
      Io::Stream* stream;
      IoError err = sheet.Path.Open(&stream);
      if (err != IoError_OK) {
        ImpLog(LogLevel::Fatal, LogChannel::Profile,
               "Could not open spritesheet {:s}\n", name);
        Window->Shutdown();
      }

      futures.emplace_back(std::tuple(
          name, std::async(std::launch::async, LoadTexture, stream, name)));
    }
    Pop();
  }

  for (auto& [name, future] : futures) {
    SpriteSheet& sheet = SpriteSheets[name];
    Texture texture = future.get();
    if (auto overlay = overlays.find(name); overlay != overlays.end()) ApplyOverlay(texture, overlay->second, name);
    std::vector<std::pair<int, float>> measured;
    if (auto it = inkMeasures.find(name); it != inkMeasures.end() && texture.Format == TexFmt_RGBA) {
      const InkMeasure& m = it->second;
      const int cells = (texture.Height / m.CellSize) * m.Columns;
      for (int cell = 1; cell < cells && (cell % m.Columns + 1) * m.CellSize <= texture.Width; cell++) {
        const uint8_t* at = texture.Buffer.data() + (size_t(cell / m.Columns) * m.CellSize * texture.Width +
                                              size_t(cell % m.Columns) * m.CellSize) * 4 + 3;
        int left = m.CellSize, right = -1;
        for (int y = 0; y < m.CellSize; y++, at += size_t(texture.Width) * 4) {
          for (int x = 0; x < left; x++)
            if (at[x * 4] > 24) left = x;
          for (int x = m.CellSize - 1; x > right; x--)
            if (at[x * 4] > 24) right = x;
        }
        if (right < 0) continue;
        // among the full-width signs, only what is drawn like a letter: narrow, from the left edge
        if (cell >= m.FirstWide && (left > m.MaxLeft || right > m.MaxRight)) continue;
        bool original = false;
        for (size_t k = 0; k + 1 < m.Keep.size(); k += 2)
          original |= (int)m.Keep[k] == cell && (int)m.Keep[k + 1] == right;
        if (!original) measured.emplace_back(cell, (float)std::min(m.CellSize, right + 1 + m.Pad));
      }
    }
    if (auto probe = inkProbes.find(name);
        probe != inkProbes.end() && texture.Format == TexFmt_RGBA) {
      const int cs = probe->second.CellSize;
      std::vector<int> centred;
      for (float cellF : probe->second.Cells) {
        const int cell = static_cast<int>(cellF);
        const int x0 = (cell % probe->second.Columns) * cs;
        const int y0 = (cell / probe->second.Columns) * cs;
        if (x0 + cs > texture.Width || y0 + cs > texture.Height) continue;
        int left = cs, right = -1;
        for (int y = y0; y < y0 + cs; y++) {
          for (int x = x0; x < x0 + cs; x++) {
            if (texture.Buffer[(size_t(y) * texture.Width + x) * 4 + 3] <= 24)
              continue;
            left = std::min(left, x - x0);
            right = std::max(right, x - x0);
          }
        }
        // ink that leaves about as much room on the right as on the left
        if (right >= 0 && left >= cs / 4 && std::abs(left - (cs - 1 - right)) <= cs / 8)
          centred.push_back(cell);
      }
      sheet.Texture = texture.Submit();
      if (!centred.empty()) CentredInkCells[sheet.Texture] = centred;
      if (!measured.empty()) MeasuredInkWidths[sheet.Texture] = std::move(measured);
      continue;
    }
    sheet.Texture = texture.Submit();
    if (!measured.empty()) MeasuredInkWidths[sheet.Texture] = std::move(measured);
  }

  Pop();

  EnsurePushMemberOfType("Sprites", LUA_TTABLE);

  PushInitialIndex();
  while (PushNextTableElement() != 0) {
    std::string name(EnsureGetKey<std::string>());

    Sprite& sprite = Sprites[name];
    sprite.Sheet = EnsureGetMember<SpriteSheet>("Sheet");
    sprite.Bounds = EnsureGetMember<RectF>("Bounds");
    if (!TryGetMember<glm::vec2>("BaseScale", sprite.BaseScale))
      sprite.BaseScale = glm::vec2(1.0f);

    Pop();
  }

  Pop();
}

}  // namespace Profile
}  // namespace Impacto