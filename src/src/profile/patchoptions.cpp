#include "patchoptions.h"

#include <cmath>

#include <ankerl/unordered_dense.h>

#include "../log.h"
#include "../spritesheet.h"
#include "profile_internal.h"
#include "sprites.h"

namespace Impacto {
namespace Profile {
namespace PatchOptions {

static ankerl::unordered_dense::map<uint32_t, std::vector<SpriteChange>> Changes;  // by texture

bool HasSpriteChanges() { return !Changes.empty(); }

// PatchOptions = { DayFirst, ..., Sprites = { { File = 6, From = rect, To = rect, Offset = {X, Y} }, ... } }
void Load() {
  Changes.clear();
  if (!TryPushMember("PatchOptions")) return;
  DayFirst = TryGetMember<bool>("DayFirst").value_or(false);
  SquishSubjects = TryGetMember<bool>("SquishSubjects").value_or(false);
  DialogueShift = TryGetMember<float>("DialogueShift").value_or(0.0f);
  LineHeightShift = TryGetMember<float>("LineHeightShift").value_or(0.0f);
  WrapWords = TryGetMember<bool>("WrapWords").value_or(false);
  PhonePadding = TryGetMember<float>("PhonePadding").value_or(0.0f);
  CallNameShift = TryGetMember<glm::vec2>("CallNameShift").value_or(glm::vec2(0.0f));
  int count = 0;
  if (TryPushMember("Sprites")) {
    ForEachProfileArray([&count](size_t) {
      const uint32_t file = EnsureGetMember<uint32_t>("File");  // in the archive "system"
      const SpriteChange change{EnsureGetMember<RectF>("From"), EnsureGetMember<RectF>("To"),
                                EnsureGetMember<glm::vec2>("Offset")};
      for (auto const& [name, sheet] : SpriteSheets)
        if (sheet.Path.Mount == "system" && sheet.Path.Id == file) Changes[sheet.Texture].push_back(change);
      count++;
    });
    Pop();
  }
  Pop();
  ImpLog(LogLevel::Info, LogChannel::Profile, "Patch: {:d} parts of pictures moved\n", count);
}

bool Apply(Sprite& sprite, CornersQuad& dest) {
  const auto it = Changes.find(sprite.Sheet.Texture);
  if (it == Changes.end()) return false;
  // the port cuts some parts out a little closer than the original does
  constexpr float Near = 3.0f;
  RectF& b = sprite.Bounds;
  for (SpriteChange const& c : it->second) {
    const float left = b.X - c.From.X, top = b.Y - c.From.Y;
    if (std::abs(left) > Near || std::abs(top) > Near || std::abs(b.Right() - c.From.Right()) > Near ||
        std::abs(b.Bottom() - c.From.Bottom()) > Near)
      continue;
    const RectF to(c.To.X + left, c.To.Y + top, b.Width + c.To.Width - c.From.Width,
                   b.Height + c.To.Height - c.From.Height);
    const glm::vec2 ex = (dest.TopRight - dest.TopLeft) / b.Width, ey = (dest.BottomLeft - dest.TopLeft) / b.Height;
    dest.TopLeft += ex * c.Offset.x + ey * c.Offset.y;
    dest.TopRight = dest.TopLeft + ex * to.Width;
    dest.BottomLeft = dest.TopLeft + ey * to.Height;
    dest.BottomRight = dest.TopRight + ey * to.Height;
    b = to;
    return true;
  }
  return false;
}

}  // namespace PatchOptions
}  // namespace Profile
}  // namespace Impacto
