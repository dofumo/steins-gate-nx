#include "patchtext.h"

#include <vector>

#include "noahfuncs.h"
#include "../../mem.h"
#include "../../profile/dialogue.h"
#include "../../profile/game.h"
#include "../../renderer/renderer.h"
#include "../../text/fonts/font.h"
#include "noah.h"

namespace Impacto {
namespace Noah {

namespace {

Fonts::CharsetFont* PatchFont() {
  Fonts::Font* const font = Profile::Dialogue::DialogueFont;
  return font && font->Type == Fonts::FontType::Charset ? static_cast<Fonts::CharsetFont*>(font) : nullptr;
}

int Advance(uint glyph, int size) { return PatchFont()->GetAdvance(glyph, size); }

// semiTokeniseSc3String: words end at spaces; a word wider than a line is cut
struct Word {
  byte *Start, *End;  // the last byte that belongs to it
  int Cost;
  bool StartsWithSpace, EndsWithLinebreak;
};
constexpr uint FullwidthSpace = 0, HalfwidthSpace = 63;

std::vector<Word> SplitWords(byte* text, int size, int lineLength) {
  std::vector<Word> words;
  Word word = {text, nullptr, 0, false, false};
  while (true) {
    const byte c = *text;
    if (c == 0xff) {
      word.End = text - 1;
      words.push_back(word);
      return words;
    }
    if (c == 0) {
      word.End = text - 1;
      word.EndsWithLinebreak = true;
      words.push_back(word);
      word = {++text, nullptr, 0, false, false};
    } else if (c == 4) {
      int value;
      text++;
      EvalAt(text, &value);
    } else if (c < 0x80) {
      text++;
    } else {
      const uint glyph = text[1] | (c & 0x7f) << 8;
      const int width = Advance(glyph, size);
      if (glyph == FullwidthSpace || glyph == HalfwidthSpace) {
        word.End = text - 1;
        words.push_back(word);
        word = {text, nullptr, width, true, false};
      } else {
        if (word.Cost + width > lineLength) {
          word.End = text - 1;
          words.push_back(word);
          word = {text, nullptr, 0, false, false};
        }
        word.Cost += width;
      }
      text += 2;
    }
  }
}

struct PlacedGlyph {
  uint Glyph;
  int X, Line;
  uint Color;
};
struct Placed {
  std::vector<PlacedGlyph> Glyphs;
  int Lines = 0;
};

// processSc3TokenList with the TrueType font
Placed PlaceWords(const std::vector<Word>& words, int lineLength, int lineCount, uint color, uint firstColor, int size) {
  Placed out;
  uint current = firstColor;
  int length = 0;
  const int spaceCost = Advance(FullwidthSpace, (int)(size * 1.5f));
  const int ellipsisCost = Advance('.', (int)(size * 1.5f)) * 3 + 4;  // (the glyph number is the character code)
  for (const Word& word : words) {
    if (out.Lines >= lineCount) break;
    int cost = word.Cost - (length == 0 && word.StartsWithSpace ? spaceCost : 0);
    if (length + cost > lineLength) {
      out.Lines++;
      length = 0;
    }
    if (out.Lines >= lineCount) {
      out.Lines--;
      break;
    }
    byte* p = length == 0 && word.StartsWithSpace ? word.Start + 2 : word.Start;
    while (p <= word.End) {
      const byte c = *p;
      if (c == 0xff || c == 0) break;
      if (c == 4) {
        int value;
        p++;
        EvalAt(p, &value);
        if (value == 0xff) value = ScrWork[2166];
        if (value == 0xfe) value = ScrWork[2167];
        if (value == 0xfd) value = ScrWork[2168];
        current = Emu::At<uint32_t>((color ? 0x14020db90 : 0x14020db94) + 8 * (int64_t)value);
      } else if (c == 0x1e) {
        p += 2;
      } else if (c < 0x80) {
        p++;
      } else {
        const uint glyph = p[1] | (c & 0x7f) << 8;
        if (out.Lines < lineCount - 1 || (out.Lines == lineCount - 1 && length + ellipsisCost < lineLength)) {
          out.Glyphs.push_back({glyph, length, out.Lines, current});
          length += Advance(glyph, size);
        }
        p += 2;
      }
    }
    if (word.EndsWithLinebreak) {
      out.Lines++;
      length = 0;
    }
  }
  if (length == 0) out.Lines--;
  if (out.Lines > 0) out.Lines++;
  return out;
}

// the text of the open TIP
byte* TipText = nullptr;
int TipHeight = 0;
constexpr int TipSize = 30, TipLineLength = 950, TipLeft = 540;  // tipReimplementation of patchdef.json
constexpr int TipLineHeight = TipSize * 3 / 2;

}  // namespace

bool Patched() { return PatchFont() != nullptr; }

uint PatchWidth(uint glyph, uint original) { return Patched() ? Advance(glyph, 32) & 0xff : original; }

void PatchDrawGlyph(uint glyph, int size, float x, float baseline, uint color, int alpha) {
  PatchFont()->DrawGlyph(glyph, size, {x, baseline}, color & 0xffffff, std::clamp(alpha / 255.0f, 0.0f, 1.0f));
}

int PatchTextWidth(byte* text, uint count, int size) {
  const uint most = count != 0 ? count : 0xff;
  int width = 0;
  for (uint n = 0; *text != 0xff && n <= most;) {
    if (*text >= 0x80) {
      width += Advance(text[1] | (*text & 0x7f) << 8, size);
      text += 2;
      n++;
    } else if (*text == 4) {
      int value;
      text++;
      EvalAt(text, &value);
    } else {
      text++;  // (the patch would not return here)
    }
  }
  return width;
}

int PatchLineCount(uint width, byte* text, uint size) {
  const int glyphSize = (int)(size * 1.5f), line = (int)(width * 1.5f);
  const Placed placed = PlaceWords(SplitWords(text, glyphSize, line), line, 255, 20, 0, glyphSize);
  return placed.Lines == 0 ? 1 : placed.Lines;
}

int PatchDrawText(int x, int y, uint width, byte* text, int color, uint size, int alpha) {
  // corrections of single places by their arguments (drawTextHook)
  constexpr int SoundColor = 0x5c3ab4;  // the list of the sound library
  if (size == 0x14 && color == SoundColor) {
    if (width == 0x212) x += 26;
    if (width == 0x10e) x -= 17;
    if (width == 0x500) {
      if (x == 0xc2) x += 17;
      if (x == 0xc3) x += 17;
      x += 8;
    }
  }
  constexpr uint SaveWidth = 0x164;  // the entries of the save menu, without the shadows
  if (width == SaveWidth && color == 0x808080) return 1;
  byte date[21];
  if (width == SaveWidth && (y == 0x96 || y == 0x117 || y == 0x198 || y == 0x21a)) {
    // year/month/day as month/day/year, with zeros for leading spaces
    int length = 0;
    while (length < 20 && text[length] != 0xff) length++;
    if (length == 20) {
      byte month[4], day[4];
      std::memcpy(month, text + 10, 4);
      std::memcpy(day, text + 16, 4);
      if (month[1] == 0x3f) month[1] = 1;
      if (day[1] == 0x3f) day[1] = 1;
      std::memcpy(date, month, 4);
      date[4] = date[10] = 0x80;
      date[5] = date[11] = 0x40;
      std::memcpy(date + 6, day, 4);
      std::memcpy(date + 12, text, 8);
      date[20] = 0xff;
      text = date;
    }
  }
  if (width == 0x104 && size == 0x18) {
    width = (uint)(width * 1.33);
    size = (uint)(size * 1.33);
  }
  // smaller until it fits
  while (width != 0 && size > 0 && PatchTextWidth(text, 0, (int)(size * 1.5)) > width * 1.5) size--;
  const int glyphSize = (int)(size * 1.5);
  const std::vector<Word> words = SplitWords(text, glyphSize, (int)(width * 1.5));
  if (width == 0) width = 10000;
  const float shift = -6.0f * glyphSize / 48.0f;
  for (const PlacedGlyph& g : PlaceWords(words, (int)(width * 2.5f), 1, color, color, glyphSize).Glyphs)
    PatchDrawGlyph(g.Glyph, glyphSize, x * 1.5f + g.X, y * 1.5f + shift + glyphSize, g.Color, alpha);
  return 1;
}

void PatchDrawParagraph(float x, float y, float width, byte* text, uint color, float size, float line, uint alpha) {
  if (color == 0x808080 && size == 18.0f) return;  // a shadow
  alpha = (uint)(alpha * 1.75) / 2;
  const float glyphSize = size * 1.5f;
  const int lineLength = (int)(width * 1.5f), lineHeight = (int)(line * 1.25f);
  const Placed placed =
      PlaceWords(SplitWords(text, (int)glyphSize, lineLength), lineLength, 255, color, color, (int)glyphSize);
  for (const PlacedGlyph& g : placed.Glyphs)
    PatchDrawGlyph(g.Glyph, (int)glyphSize, (int)x * 1.5f + g.X, (int)y * 1.5f + g.Line * lineHeight + glyphSize, g.Color,
                   (int)alpha);
}

void PatchDrawMessage(int font, uint page, int alpha, int x, int y) {
  // the page as the translated code keeps it
  const uint64_t base = page * 0x11984ull;
  const uint count = Emu::At<uint32_t>(0x1405b10ac + base);
  const auto word = [&](uint64_t table, uint i) { return Emu::At<uint32_t>(table + base + i * 4ull); };
  const auto half = [&](uint64_t table, uint i) { return (int)Emu::At<int16_t>(table + base + i * 2ull); };
  const auto cell = [&](uint64_t table, uint i) { return (int)Emu::At<uint8_t>(table + base + i); };
  for (uint i = 0; i < count; i++) {
    if ((int)word(0x1405b10e4, i) != font) continue;
    const uint glyph = cell(0x1405b8164, i) + cell(0x1405b8ac4, i) * 64;
    const int size = (int)(half(0x1405bdf24, i) * 1.5f);
    const float px = (half(0x1405ba6e4, i) + x) * 1.5f;
    const float baseline = (half(0x1405bb9a4, i) + y) * 1.5f - 6.0f * size / 48.0f + size;
    const int opacity = cell(0x1405c20c4, i) * alpha >> 8;
    if (opacity <= 0) continue;
    const uint shadow = word(0x1405b5be4, i);
    if (shadow != 0xffffffff) PatchDrawGlyph(glyph, size, px + 2.0f, baseline + 2.0f, shadow, opacity);
    PatchDrawGlyph(glyph, size, px, baseline, word(0x1405b3664, i), opacity);
  }
}

void PatchLayoutTip(byte* text) {
  TipText = text;
  const Placed placed = PlaceWords(SplitWords(text, TipSize, TipLineLength), TipLineLength, 255, 0, 0, TipSize);
  TipHeight = placed.Glyphs.empty() ? 0 : placed.Glyphs.back().Line * TipLineHeight;
}

int PatchTipHeight(int original) { return Patched() ? TipHeight : original; }

void PatchTitleInput() {
  int& selected = Emu::At<int>(0x1405afa9c);
  const int before = selected;
  FUN_140032880();
  if (!Patched() || !((before == 1 && selected == 4) || (before == 4 && selected == 1))) return;
  if (GetFlag(1930) && !GetFlag(1931)) selected = 0;
}

void PatchDrawTip(int y, uint alpha) {
  if (!TipText) return;
  Renderer->EnableScissor();
  Renderer->SetScissorRect(RectF(0.0f, TipsTextTop, Profile::Game::DesignWidth, TipsTextBottom - TipsTextTop));
  const Placed placed = PlaceWords(SplitWords(TipText, TipSize, TipLineLength), TipLineLength, 255, 0, 0, TipSize);
  for (const PlacedGlyph& g : placed.Glyphs) {
    const float baseline = y * 1.5f + g.Line * TipLineHeight + TipSize;
    if (baseline < TipsTextTop || baseline - TipSize > TipsTextBottom) continue;
    PatchDrawGlyph(g.Glyph, TipSize, TipLeft * 1.5f + g.X, baseline, 0, (int)alpha);
    PatchDrawGlyph(g.Glyph, TipSize, TipLeft * 1.5f + g.X, baseline, 0xffffff, (int)alpha);
  }
  Renderer->DisableScissor();
}

}  // namespace Noah
}  // namespace Impacto
