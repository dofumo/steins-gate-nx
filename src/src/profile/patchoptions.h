#pragma once

// What an installed translation changes in the game's program itself, not in its data: read from the patch's own files by
// profiles/sg-pc/patches.lua (root.PatchOptions). Without a patch everything here is off.

#include "../util.h"

#include <vector>

namespace Impacto {

struct Sprite;

namespace Profile {
namespace PatchOptions {

inline bool DayFirst = false;       // dates as day / month
inline bool SquishSubjects = false; // a mail list's subjects are pressed together instead of cut off
inline float DialogueShift = 0.0f, LineHeightShift = 0.0f;  // the lines in the text box
inline bool WrapWords = false;      // the phone breaks lines between words
inline float PhonePadding = 0.0f;   // room left and right of the phone's texts (1280 x 720)
inline glm::vec2 CallNameShift = {0.0f, 0.0f};  // names while calling (x) and being called (y), in 1280 x 720 rows

// Parts of the pictures that the patch keeps in other places of its sheets, or draws somewhere else on the screen
struct SpriteChange {
  RectF From, To;
  glm::vec2 Offset;
};

void Load();
// Swaps the part of a picture for the patch's own. Returns false if nothing changes
bool Apply(Sprite& sprite, CornersQuad& dest);
bool HasSpriteChanges();

}  // namespace PatchOptions
}  // namespace Profile
}  // namespace Impacto
