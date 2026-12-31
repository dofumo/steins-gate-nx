#pragma once

#include <ankerl/unordered_dense.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "../../spritesheet.h"
#include "../processedtextglyph.h"
#include "../../io/assetpath.h"

namespace Impacto::Fonts {

enum class RendererOutlineMode : uint8_t { None, BottomRight, Full };

enum class FontType : uint8_t {
  SingleSheet,
  SeparateOutlineSheet,
  LanguageBarrier,
  EdgeDetectedSingleSheet,
  EdgeDetectedSingleVariableWidthSheet,
  External,
  Charset,
};

enum class OpacityCurve : uint8_t {
  Linear,
  Smoothstep,
  CubedTransparency,
};

class Font {
 public:
  FontType Type;

  virtual ~Font() = default;

  virtual void DrawProcessedText(
      std::span<const ProcessedTextGlyph> text, float opacity,
      float outlineOpacity,
      RendererOutlineMode outlineMode = RendererOutlineMode::None,
      const SpriteSheet* maskedSheet = nullptr,
      glm::mat4 transformation = glm::mat4(1.0f)) = 0;

  void DrawProcessedText(
      std::span<const ProcessedTextGlyph> text, float opacity = 1.0f,
      RendererOutlineMode outlineMode = RendererOutlineMode::None,
      const SpriteSheet* maskedSheet = nullptr,
      glm::mat4 transformation = glm::mat4(1.0f)) {
    DrawProcessedText(text, opacity, opacity, outlineMode, maskedSheet,
                      transformation);
  }

  void DrawProcessedText(std::span<const ProcessedTextGlyph> text,
                         float opacity, float outlineOpacity,
                         RendererOutlineMode outlineMode, glm::vec2 pos,
                         const SpriteSheet* maskedSheet = nullptr) {
    DrawProcessedText(text, opacity, outlineOpacity, outlineMode, maskedSheet,
                      glm::translate(glm::mat4(1.0f), glm::vec3(pos, 0.0f)));
  }

  virtual ProcessedTextGlyph PlaceGlyph(uint32_t glyphId, glm::vec2 position,
                                        float fontSize,
                                        DialogueColorPair colors,
                                        float opacity) const = 0;

  virtual float GetAdvanceWidth(uint32_t glyphId) const = 0;

  // How far a letter of this size moves the pen on. With an AdvanceStep, only by whole steps (the game's pixels).
  float ScaledAdvance(uint32_t glyphId, float fontSize) const {
    const float advance = GetAdvanceWidth(glyphId) * fontSize / BitmapEmWidth;
    return AdvanceStep > 0.0f ? std::floor(advance / AdvanceStep + 0.001f) * AdvanceStep : advance;
  }

  float AdvanceStep = 0.0f;
  float BitmapEmWidth;
  float BitmapEmHeight;

  OpacityCurve ForegroundOpacityCurve;
  OpacityCurve OutlineOpacityCurve;

 protected:
  Font(FontType type, float bitmapEmWidth, float bitmapEmHeight,
       OpacityCurve foregroundOpacityCurve, OpacityCurve outlineOpacityCurve)
      : Type(type),
        BitmapEmWidth(bitmapEmWidth),
        BitmapEmHeight(bitmapEmHeight),
        ForegroundOpacityCurve(foregroundOpacityCurve),
        OutlineOpacityCurve(outlineOpacityCurve) {}

  static float ApplyOpacityCurve(float opacity, OpacityCurve curve);
  static std::vector<size_t> GetVisibleGlyphIds(
      std::span<const ProcessedTextGlyph> text);
};

class SingleSheetFont : public Font {
 public:
  // A sheet whose cells have room around the letters: a letter's place starts at Origin in its cell; what is drawn goes
  // from From to Past beyond the end of that place (in the sheet's design pixels, the same size as the letters')
  struct Cells {
    SpriteSheet Sheet;
    int Columns = 0;
    glm::vec2 Size, Origin, From, Past;

    // the part of the sheet for a letter; `dest`, its place on the screen, grows to match
    Sprite Get(uint32_t id, glm::vec2 letter, RectF& dest) const {
      const glm::vec2 to = glm::min(Origin + letter + Past, Size - 1.0f), size = to - From;
      const glm::vec2 scale = glm::vec2(dest.Width, dest.Height) / glm::max(letter, 1.0f), move = (From - Origin) * scale;
      dest = RectF(dest.X + move.x, dest.Y + move.y, size.x * scale.x, size.y * scale.y);
      return Sprite(Sheet, (id % Columns) * Size.x + From.x, (id / Columns) * Size.y + From.y, size.x, size.y);
    }
  };
  std::optional<Cells> Roomy;     // in place of the plain grid
  std::optional<Cells> Outlines;  // a second sheet with the letters' outlines, drawn under them (full outline mode)

  SingleSheetFont(float bitmapEmWidth, float bitmapEmHeight,
                  OpacityCurve foregroundOpacityCurve,
                  OpacityCurve outlineOpacityCurve, SpriteSheet sheet,
                  glm::ivec2 gridSize, std::vector<float>&& advanceWidths)
      : SingleSheetFont(FontType::SingleSheet, bitmapEmWidth, bitmapEmHeight,
                        foregroundOpacityCurve, outlineOpacityCurve, sheet,
                        gridSize, std::move(advanceWidths)) {}

  virtual void DrawProcessedText(std::span<const ProcessedTextGlyph> text,
                                 float opacity, float outlineOpacity,
                                 RendererOutlineMode outlineMode,
                                 const SpriteSheet* maskedSheet,
                                 glm::mat4 transformation) override;

  virtual ProcessedTextGlyph PlaceGlyph(uint32_t glyphId, glm::vec2 position,
                                        float fontSize,
                                        DialogueColorPair colors,
                                        float opacity) const override;

  virtual float GetAdvanceWidth(uint32_t glyphId) const override {
    return AdvanceWidths[glyphId];
  }

 protected:
  SpriteSheet Sheet;
  glm::ivec2 GridSize;
  glm::vec2 CellSize;

  std::vector<float> AdvanceWidths;

  SingleSheetFont(FontType fontType, float bitmapEmWidth, float bitmapEmHeight,
                  OpacityCurve foregroundOpacityCurve,
                  OpacityCurve outlineOpacityCurve, SpriteSheet sheet,
                  glm::ivec2 gridSize, std::vector<float>&& advanceWidths)
      : Font(fontType, bitmapEmWidth, bitmapEmHeight, foregroundOpacityCurve,
             outlineOpacityCurve),
        Sheet(sheet),
        GridSize(gridSize),
        CellSize(sheet.GetDimensions() / static_cast<glm::vec2>(gridSize)),
        AdvanceWidths(std::move(advanceWidths)) {}

 private:
  Sprite GetGlyph(uint32_t id) const {
    const uint16_t row = static_cast<uint16_t>(id / GridSize.x);
    const uint16_t col = static_cast<uint16_t>(id % GridSize.x);
    const float width = AdvanceWidths[id];

    return Sprite(Sheet, col * CellSize.x + 1.0f, row * CellSize.y + 1.0f,
                  width - 2.0f, BitmapEmHeight - 2.0f);
  }
};

class SeparateOutlineSheetFont : public Font {
 public:
  SeparateOutlineSheetFont(float bitmapEmWidth, float bitmapEmHeight,
                           OpacityCurve foregroundOpacityCurve,
                           OpacityCurve outlineOpacityCurve,
                           SpriteSheet foregroundSheet,
                           glm::ivec2 foregroundGridSize,
                           SpriteSheet outlineSheet, glm::ivec2 outlineGridSize,
                           std::vector<float>&& advanceWidths)
      : SeparateOutlineSheetFont(FontType::SeparateOutlineSheet, bitmapEmWidth,
                                 bitmapEmHeight, foregroundOpacityCurve,
                                 outlineOpacityCurve, foregroundSheet,
                                 foregroundGridSize, outlineSheet,
                                 outlineGridSize, std::move(advanceWidths)) {}

  virtual void DrawProcessedText(std::span<const ProcessedTextGlyph> text,
                                 float opacity, float outlineOpacity,
                                 RendererOutlineMode outlineMode,
                                 const SpriteSheet* maskedSheet,
                                 glm::mat4 transformation) override;

  virtual ProcessedTextGlyph PlaceGlyph(uint32_t glyphId, glm::vec2 position,
                                        float fontSize,
                                        DialogueColorPair colors,
                                        float opacity) const override;

  virtual float GetAdvanceWidth(uint32_t glyphId) const override {
    return AdvanceWidths[glyphId];
  }

 protected:
  SeparateOutlineSheetFont(FontType type, float bitmapEmWidth,
                           float bitmapEmHeight,
                           OpacityCurve foregroundOpacityCurve,
                           OpacityCurve outlineOpacityCurve,
                           SpriteSheet foregroundSheet,
                           glm::ivec2 foregroundGridSize,
                           SpriteSheet outlineSheet, glm::ivec2 outlineGridSize,
                           std::vector<float>&& advanceWidths)
      : Font(type, bitmapEmWidth, bitmapEmHeight, foregroundOpacityCurve,
             outlineOpacityCurve),
        ForegroundSheet(foregroundSheet),
        OutlineSheet(outlineSheet),
        ForegroundGridSize(foregroundGridSize),
        OutlineGridSize(outlineGridSize),
        ForegroundCellSize(foregroundSheet.GetDimensions() /
                           static_cast<glm::vec2>(foregroundGridSize)),
        OutlineCellSize(outlineSheet.GetDimensions() /
                        static_cast<glm::vec2>(outlineGridSize)),
        AdvanceWidths(std::move(advanceWidths)) {}

  SpriteSheet ForegroundSheet;
  SpriteSheet OutlineSheet;

  glm::ivec2 ForegroundGridSize;
  glm::ivec2 OutlineGridSize;

  glm::vec2 ForegroundCellSize;
  glm::vec2 OutlineCellSize;

  std::vector<float> AdvanceWidths;

 private:
  Sprite GetGlyph(uint32_t id) const {
    const uint16_t row = static_cast<uint16_t>(id / ForegroundGridSize.x);
    const uint16_t col = static_cast<uint16_t>(id % ForegroundGridSize.x);
    const float width = AdvanceWidths[id];

    return Sprite(ForegroundSheet, col * ForegroundCellSize.x + 1.0f,
                  row * ForegroundCellSize.y + 1.0f, width - 2.0f,
                  BitmapEmHeight - 2.0f);
  }

  Sprite GetOutlineGlyph(uint32_t id) const {
    const uint16_t row = static_cast<uint16_t>(id / OutlineGridSize.x);
    const uint16_t col = static_cast<uint16_t>(id % OutlineGridSize.x);
    const float width = AdvanceWidths[id];

    return Sprite(OutlineSheet, col * OutlineCellSize.x + 1.0f,
                  row * OutlineCellSize.y + 1.0f, width - 2.0f,
                  BitmapEmHeight - 2.0f);
  }
};

class LanguageBarrierFont final : public SeparateOutlineSheetFont {
 public:
  LanguageBarrierFont(float bitmapEmWidth, float bitmapEmHeight,
                      OpacityCurve foregroundOpacityCurve,
                      OpacityCurve outlineOpacityCurve,
                      SpriteSheet foregroundSheet,
                      glm::ivec2 foregroundGridSize, SpriteSheet outlineSheet,
                      glm::ivec2 outlineGridSize,
                      std::vector<float>&& advanceWidths,
                      glm::vec2 foregroundOffset, glm::vec2 outlineOffset)
      : SeparateOutlineSheetFont(FontType::LanguageBarrier, bitmapEmWidth,
                                 bitmapEmHeight, foregroundOpacityCurve,
                                 outlineOpacityCurve, foregroundSheet,
                                 foregroundGridSize, outlineSheet,
                                 outlineGridSize, std::move(advanceWidths)),
        ForegroundOffset(foregroundOffset),
        OutlineOffset(outlineOffset) {}

  void DrawProcessedText(std::span<const ProcessedTextGlyph> text,
                         float opacity, float outlineOpacity,
                         RendererOutlineMode outlineMode,
                         const SpriteSheet* maskedSheet,
                         glm::mat4 transformation) override;

 private:
  Sprite GetGlyph(uint32_t id) const {
    const uint16_t row = static_cast<uint16_t>(id / ForegroundGridSize.x);
    const uint16_t col = static_cast<uint16_t>(id % ForegroundGridSize.x);

    return Sprite(ForegroundSheet, col * ForegroundCellSize.x,
                  row * ForegroundCellSize.y, ForegroundCellSize.x,
                  ForegroundCellSize.y);
  }

  Sprite GetOutlineGlyph(uint32_t id) const {
    const uint16_t row = static_cast<uint16_t>(id / OutlineGridSize.x);
    const uint16_t col = static_cast<uint16_t>(id % OutlineGridSize.x);

    return Sprite(OutlineSheet, col * OutlineCellSize.x,
                  row * OutlineCellSize.y, OutlineCellSize.x,
                  OutlineCellSize.y);
  }

  glm::vec2 ForegroundOffset;
  glm::vec2 OutlineOffset;
};

class EdgeDetectedSingleSheetFont final : public SingleSheetFont {
 public:
  EdgeDetectedSingleSheetFont(float bitmapEmWidth, float bitmapEmHeight,
                              OpacityCurve opacityCurve, SpriteSheet sheet,
                              glm::ivec2 gridSize,
                              std::vector<float>&& advanceWidths,
                              float differenceFactor, float intensityShift,
                              float alphaShift)
      : SingleSheetFont(FontType::EdgeDetectedSingleSheet, bitmapEmWidth,
                        bitmapEmHeight, opacityCurve, opacityCurve, sheet,
                        gridSize, std::move(advanceWidths)),
        DifferenceFactor(differenceFactor),
        IntensityShift(intensityShift),
        AlphaShift(alphaShift) {}

  void DrawProcessedText(std::span<const ProcessedTextGlyph> text,
                         float opacity, float outlineOpacity,
                         RendererOutlineMode outlineMode,
                         const SpriteSheet* maskedSheet,
                         glm::mat4 transformation) override;

 private:
  Sprite GetGlyph(uint32_t id) const {
    const uint16_t row = static_cast<uint16_t>(id / GridSize.x);
    const uint16_t col = static_cast<uint16_t>(id % GridSize.x);
    const float width = AdvanceWidths[id];

    return Sprite(Sheet, col * CellSize.x, row * CellSize.y, width,
                  BitmapEmHeight);
  }

  float DifferenceFactor = 1.0f;
  float IntensityShift = 0.5f;
  float AlphaShift = 0.1f;
};

class EdgeDetectedSingleVariableWidthSheetFont final : public Font {
 public:
  EdgeDetectedSingleVariableWidthSheetFont(
      float bitmapEmWidth, float bitmapEmHeight, OpacityCurve opacityCurve,
      SpriteSheet sheet, Io::AssetPath& binaryPath, float differenceFactor,
      float intensityShift, float alphaShift);

  void DrawProcessedText(std::span<const ProcessedTextGlyph> text,
                         float opacity, float outlineOpacity,
                         RendererOutlineMode outlineMode,
                         const SpriteSheet* maskedSheet,
                         glm::mat4 transformation) override;

  virtual ProcessedTextGlyph PlaceGlyph(uint32_t glyphId, glm::vec2 position,
                                        float fontSize,
                                        DialogueColorPair colors,
                                        float opacity) const override;

  float GetAdvanceWidth(uint32_t glyphId) const override {
    return Data[glyphId].AdvanceSize.x;
  }

 private:
  struct GlyphData {
    Sprite GlyphSprite;
    glm::vec2 Offset;
    glm::vec2 AdvanceSize;
  };
  std::vector<GlyphData> Data;

  float DifferenceFactor = 0.8f;
  float IntensityShift = 0.48f;
  float AlphaShift = 0.36f;
};

struct ExternalFontShapedGlyph {
  uint32_t GlyphIndex;
  glm::vec2 Offset;
  glm::vec2 Advance;
};

class ExternalFont final : public Font {
 public:
  ExternalFont(std::string const& path, std::string const& logContext);
  ~ExternalFont() override;

  ExternalFont(ExternalFont const&) = delete;
  ExternalFont& operator=(ExternalFont const&) = delete;

  bool IsLoaded() const;

  std::vector<ExternalFontShapedGlyph> ShapeLine(std::string_view text,
                                                 float fontSize, float& width);
  // FreeType glyph index of a code point (0 = missing) and its advance in
  // pixels at the given size.
  uint32_t GetGlyphIndex(char32_t codepoint) const;
  float GetGlyphAdvance(uint32_t glyphIndex, float fontSize) const;
  // hint only vertically (FT_LOAD_TARGET_LIGHT)
  void SetLightHinting() { LoadFlags = LightHinting; }

  using Font::DrawProcessedText;
  void DrawProcessedText(
      std::span<const ProcessedTextGlyph> text, float opacity,
      float outlineOpacity,
      RendererOutlineMode outlineMode = RendererOutlineMode::None,
      const SpriteSheet* maskedSheet = nullptr,
      glm::mat4 transformation = glm::mat4(1.0f)) override;

  virtual ProcessedTextGlyph PlaceGlyph(uint32_t glyphId, glm::vec2 position,
                                        float fontSize,
                                        DialogueColorPair colors,
                                        float opacity) const override {
    assert(false && "TODO: Implement");
    return ProcessedTextGlyph();
  }

  float GetAdvanceWidth(uint32_t glyphId) const override {
    assert(false && "TODO: Implement");
    return BitmapEmWidth;
  }

 private:
  struct CachedGlyph {
    SpriteSheet Sheet;
    glm::vec2 Bearing{0.0f};
    glm::vec2 Size{0.0f};
  };

  CachedGlyph const& GetOrRenderGlyph(uint32_t glyphIndex, uint32_t pixelSize);

  static const int32_t LightHinting;
  int32_t LoadFlags = 0;

  void Reset();

  struct Impl;
  Impl* FontImpl;
};

// A game whose script text indexes its own character table, drawn from a
// TrueType/OpenType file: glyph id N is the N-th code point of the table.
class CharsetFont final : public Font {
 public:
  CharsetFont(std::string const& path, std::u32string charset, float emSize,
              float spaceWidth, float baseline, std::string const& logContext,
              float glyphScale = 1.0f, std::vector<uint32_t> italic = {});

  using Font::DrawProcessedText;
  void DrawProcessedText(
      std::span<const ProcessedTextGlyph> text, float opacity,
      float outlineOpacity,
      RendererOutlineMode outlineMode = RendererOutlineMode::None,
      const SpriteSheet* maskedSheet = nullptr,
      glm::mat4 transformation = glm::mat4(1.0f)) override;

  ProcessedTextGlyph PlaceGlyph(uint32_t glyphId, glm::vec2 position,
                                float fontSize, DialogueColorPair colors,
                                float opacity) const override;

  float GetAdvanceWidth(uint32_t glyphId) const override {
    return glyphId < Advances.size() ? Advances[glyphId] : BitmapEmWidth;
  }

  // Whole pixels to the next glyph of a text of the given size.
  int GetAdvance(uint32_t glyphId, int fontSize);
  // One glyph, `pen` is its origin on the baseline.
  void DrawGlyph(uint32_t glyphId, int fontSize, glm::vec2 pen, uint32_t color,
                 float opacity);

 private:
  ExternalFont Source;
  std::vector<uint32_t> GlyphIndices;
  std::vector<float> Advances;
  std::vector<bool> Spaces, Italic;
  ankerl::unordered_dense::map<int, std::vector<uint16_t>> AdvancesOfSize;
  float SpaceWidth;
  // Size of the glyphs in relation to the size of the text.
  float GlyphScale;
  // Distance of the baseline below the top of a line, in line heights.
  float Baseline;
};

}  // namespace Impacto::Fonts
