#include "yuvframe.h"
#include "../../log.h"

#include <glad/glad.h>

namespace Impacto {
namespace OpenGL {

void GLYUVFrame::Init(float width, float height) {
  Width = width;
  Height = height;
  GLuint yuv[3];

  glGenTextures(3, yuv);
  LumaId = yuv[0];
  CbId = yuv[1];
  CrId = yuv[2];
}

void GLYUVFrame::Submit(const void* luma, const void* cb, const void* cr) {
  // The textures are made once and then only filled; a film is shown at about its own size, without reduced copies.
  const auto fill = [this](GLuint id, GLsizei width, GLsizei height, const void* data) {
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (!Made) {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, data);
    } else {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RED, GL_UNSIGNED_BYTE, data);
    }
  };
  fill(LumaId, (GLsizei)Width, (GLsizei)Height, luma);
  fill(CbId, (GLsizei)(Width / 2), (GLsizei)(Height / 2), cb);
  fill(CrId, (GLsizei)(Width / 2), (GLsizei)(Height / 2), cr);
  Made = true;
}

void GLYUVFrame::Release() {
  GLuint yuv[3];
  yuv[0] = LumaId;
  yuv[1] = CbId;
  yuv[2] = CrId;
  glDeleteTextures(3, yuv);
}

}  // namespace OpenGL
}  // namespace Impacto