#pragma once

#include "texture/texture.h"
#include "spritesheet.h"

namespace Impacto {

class Mask2D {
 public:
  static void Init();

  Sprite MaskSprite;
  bool LoadSync(uint32_t maskId);
  void UnloadSync();

 private:
  Texture MaskTexture;
  SpriteSheet MaskSpriteSheet;
};

int constexpr MaxMasks2D = 128;

inline Mask2D Masks2D[MaxMasks2D];

// a mask by the number a script gives; the first one for a number without a slot
inline Mask2D& GetMask2D(int number) {
  return Masks2D[number >= 0 && number < MaxMasks2D ? number : 0];
}

}  // namespace Impacto