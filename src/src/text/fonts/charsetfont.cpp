#include "font.h"

#include "../../log.h"

namespace Impacto::Fonts {

CharsetFont::CharsetFont(std::string const& path, std::u32string charset,
                         float emSize, float spaceWidth, float baseline,
                         std::string const& logContext, float glyphScale,
                         std::vector<uint32_t> italic)
    : Font(FontType::Charset, emSize, emSize, OpacityCurve::Linear,
           OpacityCurve::Linear),
      Source(path, logContext),
      SpaceWidth(spaceWidth),
      GlyphScale(glyphScale),
      Baseline(baseline) {
  if (glyphScale != 1.0f) Source.SetLightHinting();
  GlyphIndices.reserve(charset.size());
  Spaces.reserve(charset.size());
  size_t missing = 0;
  for (const char32_t codepoint : charset) {
    const uint32_t index = Source.GetGlyphIndex(codepoint);
    if (index == 0) missing++;
    GlyphIndices.push_back(index);
    Spaces.push_back(codepoint == U' ');
  }
  Italic.resize(charset.size());
  for (const uint32_t glyphId : italic)
    if (glyphId < Italic.size()) Italic[glyphId] = true;
  for (uint32_t i = 0; i < GlyphIndices.size(); i++)
    Advances.push_back(glyphScale != 1.0f
                           ? (float)GetAdvance(i, (int)emSize)
                       : Spaces[i]
                           ? spaceWidth
                           : Source.GetGlyphAdvance(GlyphIndices[i], emSize));
  ImpLog(LogLevel::Info, LogChannel::Profile,
         "Charset font {:s}: {:d} characters, {:d} not in the font\n",
         logContext, charset.size(), missing);
}

int CharsetFont::GetAdvance(uint32_t glyphId, int fontSize) {
  constexpr uint16_t Unknown = 0xffff;
  if (glyphId >= GlyphIndices.size() || fontSize <= 0) return 0;
  std::vector<uint16_t>& advances = AdvancesOfSize[fontSize];
  if (advances.empty()) advances.resize(GlyphIndices.size(), Unknown);
  uint16_t& advance = advances[glyphId];
  if (advance == Unknown)
    advance = (uint16_t)(Spaces[glyphId]
                             ? SpaceWidth * fontSize / BitmapEmWidth
                             : Source.GetGlyphAdvance(
                                   GlyphIndices[glyphId],
                                   std::floor(fontSize * GlyphScale)));
  return advance;
}

void CharsetFont::DrawGlyph(uint32_t glyphId, int fontSize, glm::vec2 pen,
                            uint32_t color, float opacity) {
  if (!Source.IsLoaded() || glyphId >= GlyphIndices.size() || Spaces[glyphId])
    return;
  const float size = std::floor(fontSize * GlyphScale);
  if (size < 1.0f) return;
  ProcessedTextGlyph glyph;
  glyph.Colors = {color, color};
  glyph.CharId = GlyphIndices[glyphId];
  glyph.Opacity = 1.0f;
  glyph.DestRect = RectF(pen.x, pen.y, size, size);
  glyph.Position = pen;
  glm::mat4 transformation(1.0f);
  if (Italic[glyphId]) {  // slanted by a third around the origin
    transformation[1][0] = -1.0f / 3.0f;
    transformation[3][0] = pen.y / 3.0f;
  }
  Source.DrawProcessedText(std::span<const ProcessedTextGlyph>(&glyph, 1),
                           opacity, 0.0f, RendererOutlineMode::None, nullptr,
                           transformation);
}

ProcessedTextGlyph CharsetFont::PlaceGlyph(uint32_t glyphId,
                                           glm::vec2 position, float fontSize,
                                           DialogueColorPair colors,
                                           float opacity) const {
  return ProcessedTextGlyph{
      .Colors = colors,
      .CharId = glyphId,
      .Opacity = opacity,
      .DestRect = RectF(position.x, position.y,
                        (fontSize / BitmapEmWidth) * GetAdvanceWidth(glyphId),
                        fontSize),
      .Position = position,
  };
}

void CharsetFont::DrawProcessedText(std::span<const ProcessedTextGlyph> text,
                                    float opacity, float outlineOpacity,
                                    RendererOutlineMode outlineMode,
                                    const SpriteSheet* maskedSheet,
                                    glm::mat4 transformation) {
  if (!Source.IsLoaded() || maskedSheet != nullptr) return;

  // The external font draws FreeType glyph indices on a baseline
  std::vector<ProcessedTextGlyph> glyphs(text.begin(), text.end());
  for (ProcessedTextGlyph& glyph : glyphs) {
    glyph.CharId =
        glyph.CharId < GlyphIndices.size() ? GlyphIndices[glyph.CharId] : 0;
    glyph.DestRect.Y += glyph.DestRect.Height * Baseline;
    glyph.DestRect.Height *= GlyphScale;
  }
  Source.DrawProcessedText(glyphs, opacity, outlineOpacity, outlineMode,
                           nullptr, transformation);
}

}  // namespace Impacto::Fonts
