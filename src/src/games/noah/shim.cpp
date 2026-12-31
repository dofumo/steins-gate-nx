// The functions of Game_Steam.exe the translated interface code (noahcode.cpp) calls, on the engine: surfaces and
// sprites, glyphs of the font surfaces, render targets, the hit areas, sounds, script expressions.
#include "noah.h"

#include <array>
#include <memory>
#include <vector>

#include "emu.h"
#include "noahfuncs.h"
#include "patchtext.h"
#include "noahglobals.h"
#include "save.h"
#include "../../audio/audiosystem.h"
#include "../../background2d.h"
#include "../../io/vfs.h"
#include "../../loadable.h"
#include "../../log.h"
#include "../../profile/dialogue.h"
#include "../../profile/game.h"
#include "../../renderer/renderer.h"
#include "../../text/text.h"
#include "../../video/videosystem.h"
#include "../../vm/expression.h"
#include "../../vm/interface/input.h"
#include "../../vm/vm.h"

namespace Impacto {
namespace Noah {

using namespace Impacto::Vm;

namespace {

// ------------------------------------------------------------------------------------------------ surfaces

// The archives by the number the original gives them (01:02 LoadPic); the interface only uses these.
const char* ArchiveName(int archive) {
  switch (archive) {
    case 0:
      return "bg";
    case 1:
      return "chara";
    case 2:
      return "system";
    case 5:
      return "mask";
    case 13:
      return "manual";
    default:
      return nullptr;
  }
}

struct Surface : Loadable<Surface, bool, int, int> {
  Texture Pending{};
  SpriteSheet Sheet;
  int Archive = -1, File = -1;

  bool LoadSync(int archive, int file) {
    const char* mount = ArchiveName(archive);
    Io::Stream* stream = nullptr;
    if (!mount || Io::VfsOpen(mount, file, &stream) != IoError_OK) {
      ImpLog(LogLevel::Error, LogChannel::IO, "NOAH: cannot load picture {:d}/{:d}\n", archive, file);
      return false;
    }
    const bool ok = Pending.Load(stream);
    delete stream;
    return ok;
  }
  void UnloadSync() {
    if (Sheet.Texture != 0) Renderer->FreeTexture(Sheet.Texture);
    Sheet = SpriteSheet();
  }
  void MainThreadOnLoad(bool ok) {
    if (!ok) return;
    // the size before the texture was scaled to the limits of the graphics driver
    Sheet = SpriteSheet((float)Pending.Width, (float)Pending.Height);
    Sheet.Texture = Pending.Submit();
    Pending = Texture{};
  }
};
std::array<std::unique_ptr<Surface>, 512> Surfaces;

constexpr int FontSurface = 0x5b;  // 91, 92: the script's font pictures; 93, 94 the western font
constexpr float GlyphCell = 48.0f;

// The render targets of the original as surfaces (0x140021cb0) and the engine's framebuffer for each
int TargetOfSurface(int slot) {
  switch (slot) {
    case 0xcb:
      return 0;
    case 0xcc:
      return 1;
    case 200:
      return 2;
    case 0xc9:
      return 3;
    case 0xca:
      return 4;
    case 0xcf:
      return 5;
    case 0xcd:
      return 6;
    case 0xce:
      return 7;
    default:
      return -1;
  }
}
int CurrentTarget = 0;

Sprite ScreenCopy;  // the screen as drawn so far, for draws that read target 0

bool SurfaceSprite(int slot, float sx, float sy, float w, float h, Sprite& out) {
  const int target = TargetOfSurface(slot);
  if (target >= 0) {
    const RectF viewport = Window->GetViewport();
    const glm::vec2 k = viewport.GetSize() / glm::vec2(Profile::Game::DesignWidth, Profile::Game::DesignHeight);
    if (target == 0) {
      if (ScreenCopy.Sheet.Texture == 0) return false;
      out = ScreenCopy;
      const glm::vec2 c = glm::vec2(ScreenCopy.Sheet.DesignWidth, ScreenCopy.Sheet.DesignHeight) /
                          glm::vec2(Profile::Game::DesignWidth, Profile::Game::DesignHeight);
      out.Bounds = RectF(sx * c.x, sy * c.y, w * c.x, h * c.y);
      out.BaseScale = 1.0f / c;
      return true;
    }
    SpriteSheet sheet(viewport.Width, viewport.Height);
    sheet.IsScreenCap = true;
    sheet.Texture = Renderer->GetFramebufferTexture(target);
    out = Sprite(sheet, sx * k.x, sy * k.y, w * k.x, h * k.y, 1.0f / k);
    return true;
  }
  if (slot < 0 || slot >= (int)Surfaces.size()) return false;
  if (slot >= 0xd1 && slot < 0xd1 + 2 * 48) {  // the thumbnails: full saves, quick saves
    const int i = slot - 0xd1;
    SpriteSheet sheet(240.0f, 135.0f);
    sheet.Texture = ThumbnailTexture[i];
    out = Sprite(sheet, sx, sy, w, h);
    return sheet.Texture != 0;
  }
  const std::unique_ptr<Surface>& s = Surfaces[slot];
  if (s && s->Status == LoadStatus::Loaded && s->Sheet.Texture != 0) {
    out = Sprite(s->Sheet, sx, sy, w, h);
    return true;
  }
  if (slot < 100) {  // the scene's own surfaces (backgrounds 0..7 are swapped through ScrWork)
    auto bgIt = Backgrounds2D.find(slot);
    if (bgIt != Backgrounds2D.end() && bgIt->second && bgIt->second->Status == LoadStatus::Loaded) {
      out = Sprite(bgIt->second->BgSprite.Sheet, sx, sy, w, h);
      return true;
    }
  }
  static std::array<bool, 512> logged{};
  if (!logged[slot]) {
    logged[slot] = true;
    ImpLog(LogLevel::Warning, LogChannel::General, "NOAH: surface {:d} is drawn but has nothing loaded\n", slot);
  }
  return false;
}

glm::vec4 Tint(uint32_t rgb, int alpha) {
  return glm::vec4(((rgb >> 16) & 0xff) / 255.0f, ((rgb >> 8) & 0xff) / 255.0f, (rgb & 0xff) / 255.0f,
                   std::clamp(alpha / 255.0f, 0.0f, 1.0f));
}
std::array<glm::vec4, 4> Tints(uint32_t rgb, int alpha) {
  const glm::vec4 t = Tint(rgb, alpha);
  return {t, t, t, t};
}

// DAT_140587344: 0 normal, 2 additive
struct BlendScope {
  bool Additive;
  BlendScope() : Additive(_DAT_140587344 == 2) {
    if (Additive) Renderer->SetBlendMode(RendererBlendMode::Additive);
  }
  ~BlendScope() {
    if (Additive) Renderer->SetBlendMode(RendererBlendMode::Normal);
  }
};

// The font pictures have 64 cells of 48x48 in a row. The translated layout code draws them cell by cell; with a
// font made from a TrueType file (the Chinese patch) the glyph of the cell is drawn instead.
bool DrawGlyphCell(int slot, float sx, float sy, float w, float h, const RectF& dest, uint32_t color, int alpha) {
  if (slot < FontSurface || slot >= FontSurface + 4) return false;
  Fonts::Font* font = Profile::Dialogue::DialogueFont;
  if (!font || font->Type != Fonts::FontType::Charset) return false;
  if (alpha <= 0 || w <= 0 || h <= 0) return true;
  const int col = (int)(sx / GlyphCell), row = (int)(sy / GlyphCell);
  const float kx = dest.Width / w, ky = dest.Height / h;
  // the cell's origin, not the part of it that is drawn
  const int size = (int)std::lround(GlyphCell * ky);
  PatchDrawGlyph((uint)(row * 64 + col), size, dest.X - (sx - col * GlyphCell) * kx,
                 dest.Y - (sy - row * GlyphCell) * ky + size * 0.875f, color, alpha);
  return true;
}

void DrawPart(int slot, float sx, float sy, float w, float h, const RectF& dest, uint32_t color, int alpha) {
  if (alpha <= 0 || w == 0.0f || h == 0.0f) return;
  if (DrawGlyphCell(slot, sx, sy, w, h, dest, color, alpha)) return;
  Sprite sprite;
  if (!SurfaceSprite(slot, sx, sy, w, h, sprite)) return;
  BlendScope blend;
  Renderer->DrawSprite(sprite, dest, Tint(color, alpha));
}

void DrawTurned(int slot, float sx, float sy, float w, float h, float dx, float dy, uint32_t color, int alpha,
                float angle, float scaleX, float scaleY) {
  Sprite sprite;
  if (alpha <= 0 || !SurfaceSprite(slot, sx, sy, w, h, sprite)) return;
  glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(w * 0.5f + dx, h * 0.5f + dy, 0.0f));
  m = glm::rotate(m, angle * 6.2831855f / 65536.0f, glm::vec3(0.0f, 0.0f, 1.0f));
  BlendScope blend;
  Renderer->DrawSprite(sprite, RectF(-w * scaleX * 0.5f, -h * scaleY * 0.5f, w * scaleX, h * scaleY), m,
                       Tint(color, alpha));
}

const Sc3VmThread* CurrentThread = nullptr;

}  // namespace

// ------------------------------------------------------------------------------------------------ memory

void Emu::Init() {
  if (Mem) return;
  Mem = static_cast<uint8_t*>(std::calloc(End - Base, 1));
  for (int i = 0; i < InitialDataCount; i++) std::memcpy(Mem + InitialData[i].Offset, InitialData[i].Bytes, 16);
  for (int i = 0; i < InitialPointerCount; i++)
    *reinterpret_cast<uint8_t**>(Mem + InitialPointers[i].Offset) = Mem + InitialPointers[i].Target;
  // the vertex arena of 0x140023bb0 (0x140021cb0 allocates it)
  static std::vector<uint8_t> arena(4 << 20);
  DAT_140231c40 = 8;
  DAT_140231c44 = 8;
  DAT_140231c68 = (uint32_t)arena.size();
  *reinterpret_cast<void**>(&DAT_140231c48) = arena.data();
  static std::vector<uint8_t> particles(0x360000);
  *reinterpret_cast<void**>(&DAT_14056cdb0) = particles.data();
  // character widths in 1/32 (messages, everything else): with a font made from a TrueType file they are the font's own
  if (Fonts::Font* font = Profile::Dialogue::DialogueFont; font && font->Type == Fonts::FontType::Charset)
    for (int i = 0; i < 400; i++)
      At<uint8_t>(0x1401da120 + i) = At<uint8_t>(0x1401da350 + i) = (uint8_t)(i == 0 ? 13 : PatchWidth(i, 32));
  // the play modes of the sound library, a vector (0x140001320): once, one again, all again, random
  static uint32_t modes[4] = {At<uint32_t>(0x1401f08b0), At<uint32_t>(0x1401f08b4), At<uint32_t>(0x1401f08b8),
                              At<uint32_t>(0x1401f08bc)};
  At<uint32_t*>(0x141bb0548) = modes;
  At<uint32_t*>(0x141bb0550) = modes + 4;
  // allocated at the start: lines read, pictures seen, TIPS flags
  At<uint8_t*>(0x1417acb80) = static_cast<uint8_t*>(std::calloc(0xb400, 1));
  At<uint8_t*>(0x1417acb70) = static_cast<uint8_t*>(std::calloc(0x4b0, 1));
  At<uint8_t*>(0x1417ac2e0) = static_cast<uint8_t*>(std::calloc(0x400, 1));
  // the window object: only its settings bytes are read
  // the pad: only its default bindings are used, for the icons of the config page (0x14005a050, "restore defaults")
  uint8_t* pad = static_cast<uint8_t*>(std::calloc(0x400, 1));
  At<uint8_t*>(0x1417add58) = pad;
  static const uint8_t bindings[11] = {0, 1, 2, 3, 7, 6, 4, 5, 9, 10, 11};  // +0x184..0x18e
  static const uint8_t places[11] = {0xac, 0xae, 0xb0, 0xb2, 0xba, 0xb8, 0xb4, 0xb6, 0xbe, 0xc0, 0xc2};
  for (int i = 0; i < 11; i++) {
    pad[0x184 + i] = bindings[i];
    At<int16_t>(0x141dd9f00 + places[i]) = bindings[i];
  }
  // the list of hit areas (0x48 bytes each)
  static std::vector<uint8_t> areas(0x48 * 1024);
  DAT_1417adf98 = 1024;
  DAT_141badf88 = reinterpret_cast<uint64_t>(areas.data());
  // what the start of the program does (0x14001d560): button masks, default settings
  FUN_140047490();
  FUN_14005fe10();
  if (Patched()) {  // the operation guide of the title (SaveMenuGuideButton)
    constexpr uint32_t Guide[] = {107, 10010, 109, 10020, 71, 59, 10100, 105, 10000, 255};
    std::memcpy(&At<uint32_t>(0x1401d82a0 + 19 * 20 * 4), Guide, sizeof(Guide));
  }
  At<int>(0x1417abc0c) = 1;
  At<int>(0x140587348) = 0xff;
  for (int page = 0; page < 3; page++) At<uint8_t>(0x1405b10b5 + page * 0x11984) = (uint8_t)(3 + page);  // voices
  for (int page = 0; page < 10; page++) FUN_14003ea10(page);
  int lines = 0;
  for (int i = 0; At<uint32_t>(0x14020d5a0 + 4 * i) != 0xffff; i++)
    lines += At<int>(0x1401d8c40 + 8 * At<uint32_t>(0x14020d5a0 + 4 * i));
  At<int>(0x1417add48) = lines;
}

void ReleaseSurface(int slot) {
  if (slot >= 0 && slot < (int)Surfaces.size() && Surfaces[slot] && Surfaces[slot]->Status == LoadStatus::Loaded)
    Surfaces[slot]->Unload();
}

bool LoadSurface(int slot, int archive, int file) {
  if (slot < 0 || slot >= (int)Surfaces.size()) return true;
  if (!Surfaces[slot]) Surfaces[slot] = std::make_unique<Surface>();
  Surface& s = *Surfaces[slot];
  if (s.Status == LoadStatus::Loading) return false;
  if (s.Status == LoadStatus::Loaded && s.Archive == archive && s.File == file) return true;
  s.Archive = archive;
  s.File = file;
  s.LoadAsync(archive, file);
  return false;
}

glm::ivec2 SurfaceSize(int slot) {
  if (slot < 0 || slot >= (int)Surfaces.size() || !Surfaces[slot]) return {0, 0};
  return {(int)Surfaces[slot]->Sheet.DesignWidth, (int)Surfaces[slot]->Sheet.DesignHeight};
}

// The original's description of a picture (0x141d1b200, 0x1b0 bytes per surface), of which its code reads the size as
// (+72 * +76) / +68 and (+74 * +78) / +6a: size in file, texture and scale.
void DescribeSurface(int slot, const SpriteSheet* sheet) {
  uint8_t* const info = &Emu::At<uint8_t>(0x141d1b200 + (uint64_t)slot * 0x1b0);
  info[0x30] = sheet != nullptr;
  if (!sheet) return;
  const uint16_t w = (uint16_t)sheet->DesignWidth, h = (uint16_t)sheet->DesignHeight;
  for (const int at : {0x68, 0x6c, 0x72, 0x76}) std::memcpy(info + at, &w, 2);
  for (const int at : {0x6a, 0x6e, 0x74, 0x78}) std::memcpy(info + at, &h, 2);
}

void DescribeSurfaces() {
  for (int slot = 0; slot < 0xc8; slot++) {
    const std::unique_ptr<Surface>& s = Surfaces[slot];
    if (s && s->Status == LoadStatus::Loaded) {
      DescribeSurface(slot, &s->Sheet);
      continue;
    }
    const auto bg = slot < 100 ? Backgrounds2D.find(slot) : Backgrounds2D.end();
    const bool loaded = bg != Backgrounds2D.end() && bg->second && bg->second->Status == LoadStatus::Loaded;
    DescribeSurface(slot, loaded ? &bg->second->BgSprite.Sheet : nullptr);
  }
}

void CopyScreen() {
  const RectF viewport = Window->GetViewport();
  if (ScreenCopy.Sheet.Texture == 0 || ScreenCopy.Sheet.DesignWidth != viewport.Width ||
      ScreenCopy.Sheet.DesignHeight != viewport.Height) {
    if (ScreenCopy.Sheet.Texture != 0) Renderer->FreeTexture(ScreenCopy.Sheet.Texture);
    std::vector<uint8_t> black((size_t)viewport.Width * (size_t)viewport.Height * 4, 0);
    ScreenCopy.Sheet.Texture =
        Renderer->SubmitTexture(TexFmt_RGBA, black.data(), (int)viewport.Width, (int)viewport.Height);
  }
  Renderer->CaptureScreencap(ScreenCopy);
}

// ------------------------------------------------------------------------------------------------ drawing

// filled rectangle
void FUN_140022790(float x, float y, float w, float h, uint color, int alpha) {
  if (alpha <= 0 || w == 0.0f || h == 0.0f) return;
  BlendScope blend;
  Renderer->DrawQuad(RectF(x, y, w, h), Tint(color, alpha));
}

// part of a surface in its own size
void FUN_1400228b0(int slot, float sx, float sy, float w, float h, float dx, float dy, uint color, int alpha) {
  if (Patched()) {  // single places the patch corrects (drawSpriteCHNHook)
    if (slot == 157 && sx == 442.0f && sy == 1272.0f) dx += 36.0f;
    if (slot == 80) {
      if (w == 42.0f && h == 42.0f && dy == 988.0f && (dx == 1651.0f || dx == 1703.0f || dx == 1755.0f)) dx += 100.0f;
      if (sy == 1640.0f || sy == 1936.0f) {
        sy += 4.0f;
        h -= 9.0f;
        dy += 9.0f;
      }
    }
  }
  DrawPart(slot, sx, sy, w, h, RectF(dx, dy, w, h), color, alpha);
}

// part of a surface stretched over (x0, y0)..(x1, y1)
void FUN_140022b00(int slot, float sx, float sy, float w, float h, float x0, float y0, float x1, float y1, uint color,
                   int alpha, int) {
  DrawPart(slot, sx, sy, w, h, RectF(x0, y0, x1 - x0, y1 - y0), color, alpha);
}

// around its centre in twice the size, surface 0x63 (0x141d25910)
void FUN_140022d00(undefined8, float sx, float sy, float w, float h, float dx, float dy, undefined8, int alpha) {
  DrawTurned(0x63, sx, sy, w, h, dx, dy, 0xffffff, alpha, 0.0f, 2.0f, 2.0f);
}

// part of a surface over (x0, y0)..(x1, y1), where the mask surface has passed the fade position
void FUN_140023260(int slot, int maskSlot, float sx, float sy, float w, float h, float x0, float y0, float x1, float y1,
                   float mx, float my, float mw, float mh, uint color, int alpha, int, int progress) {
  Sprite sprite, mask;
  if (alpha <= 0 || w == 0.0f || h == 0.0f) return;
  if (!SurfaceSprite(slot, sx, sy, w, h, sprite) || !SurfaceSprite(maskSlot, 0, 0, 0, 0, mask)) return;
  const RectF dest(x0, y0, x1 - x0, y1 - y0);
  BlendScope blend;
  // unlike DrawMaskedSprite this takes the part of the mask picture that is used
  Renderer->DrawMaskedSpriteOverlay(sprite, mask, dest, RectF(mx, my, mw, mh), std::clamp(progress, 0, 0x110), 0x10,
                                    glm::mat4(1.0f), glm::mat4(1.0f), Tints(color, alpha), false, true);
}

// a glyph stretched over a rectangle; `inset` leaves out the border of the cell
void FUN_140024110(int slot, float sx, float sy, float w, float h, float x0, float y0, float x1, float y1, uint color,
                   int alpha, schar inset) {
  if (inset != 0) {
    w -= 2.0f;
    h -= 2.0f;
    sx += 1.0f;
    sy += 1.0f;
  }
  DrawPart(slot, sx, sy, w, h, RectF(x0, y0, x1 - x0, y1 - y0), color, alpha);
}

// backlog glyph: cut off above and below the list (the mask picture 0x9a of the original)
void FUN_140024270(undefined8 field, undefined8, float sx, float sy, float w, float h, float x0, float y0, float x1,
                   float y1, float, float, float, undefined8, uint color, int alpha) {
  if (y1 <= ListTop || y0 >= ListBottom) return;
  Renderer->EnableScissor();
  Renderer->SetScissorRect(RectF(0.0f, ListTop, Profile::Game::DesignWidth, ListBottom - ListTop));
  if (Patched()) {  // the first pass (its first argument is the fourth byte of an entry) draws the shadow
    const float size = (y1 - y0) * 0.95f, shadow = (uint)field % 4 == 3 ? 2.0f : 0.0f;
    PatchDrawGlyph((uint)(sy / GlyphCell) * 64 + (uint)(sx / GlyphCell), (int)size, x0 + shadow,
                   y0 - 6.0f + size + shadow, color, alpha);
  } else {
    DrawPart(FontSurface, sx, sy, w, h, RectF(x0, y0, x1 - x0, y1 - y0), color, alpha);
  }
  Renderer->DisableScissor();
}

// TIPS glyph: the same with the mask picture 0x9c
void FUN_140024440(undefined8, undefined8, float sx, float sy, float w, float h, float, float, float x0, float y0,
                   float x1, float y1, uint color, int alpha) {
  if (y1 <= TipsTextTop || y0 >= TipsTextBottom) return;
  Renderer->EnableScissor();
  Renderer->SetScissorRect(RectF(0.0f, TipsTextTop, Profile::Game::DesignWidth, TipsTextBottom - TipsTextTop));
  DrawPart(FontSurface, sx, sy, w, h, RectF(x0, y0, x1 - x0, y1 - y0), color, alpha);
  Renderer->DisableScissor();
}

// the running movie over the screen
void FUN_140024b60(int, undefined8, int alpha) {
  if (alpha > 0) Video::VideoRender(std::min(alpha / 255.0f, 1.0f));
}
void FUN_140024c20(int channel, undefined8, int alpha) { FUN_140024b60(channel, 0, alpha); }

// turned (0x10000 = a full turn) and scaled (0x100 = 1) around its centre
void FUN_140025450(int slot, float sx, float sy, float w, float h, float dx, float dy, uint color, int alpha,
                   undefined8, undefined8 angle, int scaleX, int scaleY) {
  DrawTurned(slot, sx, sy, w, h, dx, dy, color, alpha, (float)(int)angle, scaleX / 256.0f, scaleY / 256.0f);
}

// triangles: vertices of 5 floats (x, y, z, u, v), 16 bit indices
void FUN_140023950(undefined8, int slot, undefined8 vertices, undefined4 vertexCount, longlong indices,
                   undefined4 indexCount, undefined8*, uint color, uint alpha) {
  Sprite sprite;
  if (!SurfaceSprite(slot, 0, 0, 0, 0, sprite)) return;
  const float* v = reinterpret_cast<const float*>(vertices);
  std::vector<VertexBufferSprites> verts(vertexCount);
  const glm::vec4 tint = Tint(color, (int)alpha);
  for (VertexBufferSprites& o : verts) {
    o.Position = {v[0], v[1]};
    o.UV = {v[3], v[4]};
    o.Tint = tint;
    v += 5;
  }
  BlendScope blend;
  Renderer->DrawPrimitives(sprite.Sheet, ShaderProgramType::Sprite, verts,
                           std::span<const uint16_t>(reinterpret_cast<const uint16_t*>(indices), indexCount));
}

// rain, snow and leaves: triangles in the arena 0x14056cdb0, 9 floats per vertex: x, y, z, r, g, b, a and the place
// in the picture in pixels
void FUN_140023e50(int slot, undefined8, int triangles, int) {
  Sprite sprite;
  if (triangles <= 0 || !SurfaceSprite(slot, 0, 0, 0, 0, sprite)) return;
  const float* v = *reinterpret_cast<const float**>(&DAT_14056cdb0);
  static std::vector<VertexBufferSprites> verts;
  static std::vector<uint16_t> indices;
  BlendScope blend;
  while (triangles > 0) {
    const int count = std::min(triangles, 20000) * 3;
    verts.resize(count);
    indices.resize(count);
    for (int i = 0; i < count; i++, v += 9) {
      verts[i].Position = {v[0], v[1]};
      verts[i].Tint = {v[3], v[4], v[5], v[6]};
      verts[i].UV = {v[7] / sprite.Sheet.DesignWidth, v[8] / sprite.Sheet.DesignHeight};
      indices[i] = (uint16_t)i;
    }
    Renderer->DrawPrimitives(sprite.Sheet, ShaderProgramType::Sprite, verts, indices);
    triangles -= count / 3;
  }
}

// the turning frame of the delusion trigger (surface 0xaf)
void DrawTriggerFrame() {
  Sprite sprite;
  if (!SurfaceSprite(0xaf, -4000.0f, -4000.0f, 9024.0f, 9024.0f, sprite)) return;
  glm::mat4 m = glm::translate(
      glm::mat4(1.0f), glm::vec3((float)(DAT_14053587c + 0x3c0), 540.0f, 0.0f));
  m = glm::rotate(m, (float)Emu::At<uint32_t>(0x14053589c) * 6.2831855f / 65536.0f, glm::vec3(0.0f, 0.0f, 1.0f));
  BlendScope blend;
  Renderer->DrawSprite(sprite, RectF(-6000.0f, -6000.0f, 12000.0f, 12000.0f), m, glm::vec4(1.0f));
}

void FUN_140016d80(int bg, uint sx, uint sy, uint w, uint h, int dx, int dy, uint dw, uint dh, int alpha) {
  DrawPart(ScrWork[bg + 0xd48], (float)sx, (float)sy, (float)w, (float)h,
           RectF((float)dx, (float)dy, (float)dw, (float)dh), 0xffffff, alpha);
}

// title: a light runs over the logo every ten seconds, 32 pictures of 320x180 in the title sheet (surface 3) times
// the logo in white below it
void FUN_14002f240() {
  uint32_t& frame = Emu::At<uint32_t>(0x1405b0994);
  if (++frame > 600) {
    frame = 0;
    return;
  }
  if (frame <= 0x239) return;
  const float step = (float)(frame - 1 - 0x239);
  Sprite logo, light;
  if (!SurfaceSprite(3, 0.0f, Emu::At<float>(0x1401f0504), 1920.0f, 1080.0f, logo) ||
      !SurfaceSprite(3, step * Emu::At<float>(0x1401f01fc) / Emu::At<float>(0x1401effdc),
                     step * Emu::At<float>(0x1401f0110) / Emu::At<float>(0x1401effdc) + Emu::At<float>(0x1401f0718),
                     320.0f, 180.0f, light))
    return;
  const RectF screen(0.0f, 0.0f, 1920.0f, 1080.0f);
  Renderer->SetBlendMode(RendererBlendMode::Additive);
  Renderer->DrawMaskedSpriteOverlay(logo, light, screen, screen, 256, 256, glm::mat4(1.0f), glm::mat4(1.0f),
                                    glm::vec4(1.0f), false, false);
  Renderer->SetBlendMode(RendererBlendMode::Normal);
}

void FUN_1400252f0(float* out, uint color, int alpha) {
  const glm::vec4 t = Tint(color, alpha);
  std::memcpy(out, &t, 16);
}

// render target by the address of its object (0x141d7d290 + n * 0xeb0)
void FUN_140071a90(longlong*, longlong target, schar) {
  const int index = (int)((target - (longlong)(Emu::Mem + (0x141d7d290 - Emu::Base))) / 0xeb0);
  if (CurrentTarget == 0 && index == 7) CopyScreen();  // the drawings there start with a copy of the screen
  CurrentTarget = index;
  Renderer->SetFramebuffer(index);
  if (index != 0) Renderer->ClearFramebuffer(index, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
}

// ------------------------------------------------------------------------------------------------ script

// 0x14001ea10: the expression at the instruction pointer of a thread (+0x158), which it moves
void FUN_14001ea10(longlong thread, undefined4* out) {
  uint8_t*& ip = *reinterpret_cast<uint8_t**>(thread + 0x158);
  Sc3VmThread t = CurrentThread ? *CurrentThread : Sc3VmThread{};
  for (const bool msb : {false, true}) {
    for (uint32_t b = 0; b < MaxLoadedScripts; b++) {
      const std::span<uint8_t> buf = msb ? MsbBuffers[b] : ScriptBuffers[b];
      if (buf.empty() || ip < buf.data() || ip >= buf.data() + buf.size()) continue;
      t.ScriptBufferId = b;
      t.UseMSBBuffers = msb;
      t.IpOffset = (uint32_t)(ip - buf.data());
      const int v = ExpressionEval(&t, msb);
      ip = buf.data() + t.IpOffset;
      if (out) *out = (undefined4)v;
      return;
    }
  }
  ImpLog(LogLevel::Error, LogChannel::VM, "NOAH: expression outside the scripts\n");
  ip += ExpressionSkip(ip);
  if (out) *out = 0;
}

void EvalAt(uint8_t*& p, void* out) {
  uint8_t view[0x160];
  *reinterpret_cast<uint8_t**>(view + 0x158) = p;
  undefined4 value = 0;
  FUN_14001ea10(reinterpret_cast<longlong>(view), &value);
  std::memcpy(out, &value, 4);
  p = *reinterpret_cast<uint8_t**>(view + 0x158);
}

void SyncScripts() {
  for (uint32_t b = 0; b < 16; b++) {
    reinterpret_cast<uint8_t**>(&DAT_1417adcb0)[b] = ScriptBuffers[b].data();
    reinterpret_cast<uint8_t**>(&DAT_1417abc10)[b] = MsbBuffers[b].data();
    reinterpret_cast<int32_t*>(&DAT_14020ddf0)[b] = (int32_t)LoadedScriptMetas[b].Id;
  }
}

void LoadVoiceTable(int file) {
  static void* table = nullptr;
  void* data;
  int64_t size;
  if (Io::VfsSlurp("system", file, data, size) != IoError_OK) return;
  std::free(table);
  table = data;
  *reinterpret_cast<void**>(&DAT_1417ac1b0) = table;
}

uint32_t MesIndex(uint32_t buffer, uint32_t id) {
  const std::span<uint8_t> msb = MsbBuffers[buffer];
  if (msb.size() < 16) return 0;
  uint32_t count;
  std::memcpy(&count, msb.data() + 8, 4);
  for (uint32_t i = 0; i < count && 24 + i * 8 <= msb.size(); i++) {
    uint32_t entry;
    std::memcpy(&entry, msb.data() + 16 + i * 8, 4);
    if (entry == id) return i;
  }
  ImpLog(LogLevel::Error, LogChannel::VM, "NOAH: message {:d} is not in the text of buffer {:d}\n", id, buffer);
  return 0;
}

namespace {
// The save code reads and writes the main story thread (ScrWork 3304) in the original's thread pool (0x1417a2f00).
struct ThreadField {
  uint16_t Offset;
  uint32_t Sc3VmThread::* Field;
};
constexpr ThreadField ThreadFields[] = {
    {0x10, &Sc3VmThread::ExecPriority}, {0x14, &Sc3VmThread::GroupId},        {0x18, &Sc3VmThread::WaitCounter},
    {0x1c, &Sc3VmThread::ScriptParam},  {0x24, &Sc3VmThread::LoopCounter},    {0x2c, &Sc3VmThread::CallStackDepth},
    {0x74, &Sc3VmThread::ScriptBufferId}, {0x13c, &Sc3VmThread::DialoguePageId}};

Sc3VmThread* StoryThread(uint8_t*& mirror) {
  const uint32_t id = (uint32_t)ScrWork[3304] & 0x7fffffff;
  if (ScrWork[3304] == 0 || id >= MaxThreads) return nullptr;
  mirror = &Emu::At<uint8_t>(0x1417a2f00 + id * 0x160);
  return &ThreadPool[id];
}
}  // namespace

void StoreStoryThread() {
  uint8_t* m;
  const Sc3VmThread* t = StoryThread(m);
  if (!t) return;
  const auto put = [&](int offset, uint32_t v) { std::memcpy(m + offset, &v, 4); };
  for (const ThreadField& f : ThreadFields) put(f.Offset, t->*f.Field);
  put(0x28, t->LoopLabelNum);
  for (int i = 0; i < MaxCallStackDepth; i++) {
    put(0x30 + 4 * i, t->ReturnIds[i]);
    put(0x50 + 4 * i, t->ReturnScriptBufferIds[i]);
  }
  for (int i = 0; i < 16; i++) put(0xbc + 4 * i, t->Variables[i]);
  const uint8_t* const ip = ScriptBuffers[t->ScriptBufferId].data() + t->IpOffset;
  std::memcpy(m + 0x158, &ip, sizeof(ip));
}

void LoadStoryThread() {
  uint8_t* m;
  Sc3VmThread* t = StoryThread(m);
  if (!t) return;
  const auto get = [&](int offset) {
    uint32_t v;
    std::memcpy(&v, m + offset, 4);
    return v;
  };
  // from a save file: nothing that leaves the buffers and the call stack
  uint8_t* ip;
  std::memcpy(&ip, m + 0x158, sizeof(ip));
  const uint32_t buffer = get(0x74), depth = get(0x2c);
  bool valid = buffer < std::size(ScriptBuffers) && depth <= MaxCallStackDepth;
  for (uint32_t i = 0; valid && i < depth; i++) valid = get(0x50 + 4 * i) < std::size(ScriptBuffers);
  if (!valid) {
    ImpLog(LogLevel::Error, LogChannel::VM, "NOAH: the story thread of the save is damaged: buffer {:d}, depth {:d}\n",
           buffer, depth);
    return;
  }
  for (const ThreadField& f : ThreadFields) t->*f.Field = get(f.Offset);
  t->LoopLabelNum = (uint16_t)get(0x28);
  for (int i = 0; i < MaxCallStackDepth; i++) {
    t->ReturnIds[i] = (uint16_t)get(0x30 + 4 * i);
    t->ReturnScriptBufferIds[i] = get(0x50 + 4 * i);
  }
  for (int i = 0; i < 16; i++) t->Variables[i] = get(0xbc + 4 * i);
  t->IpOffset = (uint32_t)(ip - ScriptBuffers[t->ScriptBufferId].data());
}

void RunHandler(Handler handler, Sc3VmThread* thread) {
  using Impacto::Vm::Interface::PADinputButtonWentDown;
  Emu::Init();
  SyncScripts();
  SyncInput();
  alignas(8) uint8_t view[0x160] = {};
  uint8_t* const code = ScriptBuffers[thread->ScriptBufferId].data();
  *reinterpret_cast<uint8_t**>(view + 0x158) = code + thread->IpOffset;
  *reinterpret_cast<uint32_t*>(view + 0x1c) = thread->ScriptParam;
  *reinterpret_cast<uint32_t*>(view + 0x74) = thread->ScriptBufferId;
  *reinterpret_cast<uint32_t*>(view + 0x13c) = thread->DialoguePageId;
  if (handler == FUN_140054610 || handler == FUN_14005aae0 || handler == FUN_14004f640) ReadThumbnail();
  StoreStoryThread();
  CurrentThread = thread;
  DAT_14179cd24 = 0;
  handler(reinterpret_cast<longlong>(view));
  CurrentThread = nullptr;
  thread->IpOffset = (uint32_t)(*reinterpret_cast<uint8_t**>(view + 0x158) - code);
  thread->ScriptParam = *reinterpret_cast<uint32_t*>(view + 0x1c);
  thread->DialoguePageId = *reinterpret_cast<uint32_t*>(view + 0x13c);
  if (DAT_14179cd24 != 0) BlockCurrentScriptThread = true;
  PADinputButtonWentDown = DAT_1405a70d4;  // the clicks on buttons that the handler turned into pad buttons
}

// ------------------------------------------------------------------------------------------------ input, sound, misc

ulonglong FUN_140062e60(int group, int index, schar) { return AreaHovered(group, index); }

ulonglong FUN_140063410(longlong*, uint) { return 0; }  // Steam achievements
void FUN_140047f50(int) {}                              // the count of achievements
void FUN_140010c80() {}                                 // vector subscript out of range

// name of a key for the config screen: a phone has none
undefined8 FUN_140064030(undefined8*) { return 0; }

void _ltoa_s(long value, void* text, size_t size, int) { std::snprintf((char*)text, size, "%ld", value); }

// the loudspeaker beside a line of the backlog that has a voice; lit on the selected line
void BacklogVoiceIcon(int y, uint32_t entry, int alpha) {
  const float top = (float)y * 1.5f + Emu::At<float>(0x1401f0044) + Emu::At<float>(0x1401f0794);
  if (top + 36.0f <= ListTop || top >= ListBottom) return;
  const bool lit = Emu::At<int>(0x1405b0a58) == 1 && Emu::At<uint32_t>(0x14080f34c) == entry;
  Renderer->EnableScissor();
  Renderer->SetScissorRect(RectF(0.0f, ListTop, Profile::Game::DesignWidth, ListBottom - ListTop));
  DrawPart(0x99, 28.0f, lit ? 1184.0f : 1148.0f, 42.0f, 36.0f, RectF(93.0f, top, 42.0f, 36.0f), 0xffffff, alpha);
  Renderer->DisableScissor();
}

// ------------------------------------------------------------------------------------------------ not drawn yet

namespace {
void Missing(const char* what) {
  static std::vector<const char*> logged;
  if (std::find(logged.begin(), logged.end(), what) != logged.end()) return;
  logged.push_back(what);
  ImpLog(LogLevel::Warning, LogChannel::General, "NOAH: {:s} is not implemented\n", what);
}
}  // namespace

void FUN_140024f00(int, uint, uint) { Missing("blend 0x140024f00"); }
void FUN_1400250c0(int, uint, int, ulonglong, int, int) { Missing("masked blend 0x1400250c0"); }
}  // namespace Noah
}  // namespace Impacto
