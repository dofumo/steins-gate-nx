#pragma once
// What the LanguageBarrier patch changes in the running Game_Steam.exe, for the translated code: its text drawing with
// a TrueType font and small corrections of the original. Follows the public source of the version the Chinese patch
// 1.0.2 was made with: https://github.com/CommitteeOfZero/LanguageBarrier64 (5988538), with the hooks that
// languagebarrier/log.txt and gamedef.json of the patch show as active. Without the patch nothing here is used.
#include "emu.h"

namespace Impacto {
namespace Noah {

bool Patched();

// dialogueLayoutWidthLookup1..3: the width of a glyph in a message, 1/32 of its size; the original's for the unpatched
uint PatchWidth(uint glyph, uint original);

int PatchDrawText(int x, int y, uint width, byte* text, int color, uint size, int alpha);              // 0x140045830
void PatchDrawParagraph(float x, float y, float width, byte* text, uint color, float size, float line,  // 0x140045c30
                        uint alpha);
int PatchLineCount(uint width, byte* text, uint size);  // 0x1400460d0
int PatchTextWidth(byte* text, uint count, int size);   // 0x140046320
void PatchDrawMessage(int font, uint page, int alpha, int x, int y);  // 0x14003f2a0, 0x14003ef60
void PatchLayoutTip(byte* text);                                      // 0x140040f70 for the text of a TIP
int PatchTipHeight(int original);
void PatchTitleInput();  // around 0x140032880: "blue sky" by key
void PatchDrawTip(int y, uint alpha);  // 0x140046ad0
// a cell of the font pictures: the glyph with its left end at x and the top of its line at y
void PatchDrawGlyph(uint glyph, int size, float x, float baseline, uint color, int alpha);

}  // namespace Noah
}  // namespace Impacto
