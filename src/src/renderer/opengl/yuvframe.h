#pragma once

#include "../yuvframe.h"

namespace Impacto {
namespace OpenGL {

class GLYUVFrame : public YUVFrame {
 public:
  void Init(float width, float height) override;

  void Submit(const void* luma, const void* cb, const void* cr) override;
  void Release() override;

 private:
  bool Made = false;
};

}  // namespace OpenGL
}  // namespace Impacto