// PNG pictures with 8 bits per channel (all that the games of this engine have), decoded in one go with libdeflate:
// several times faster than reading them piece by piece, which is what a background waits for on a small processor.
// Anything else is left to the general loader.
#include "texture.h"

#include <cstring>
#include <vector>

#include <libdeflate.h>

#include "../io/stream.h"
#include "../log.h"

#if defined(__ARM_NEON)
#include <arm_neon.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace Impacto {
namespace TexLoad {

static uint32_t Be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static inline uint8_t Paeth(int a, int b, int c) {
  const int pa = std::abs(b - c), pb = std::abs(a - c), pc = std::abs(a + b - 2 * c);
  return (uint8_t)(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
}

// One row: src (filtered) and the row above -> dst. Four bytes are read and written per pixel even for three, the
// buffers have room for it.
template <int Bpp>
static void Unfilter(int filter, uint8_t* dst, const uint8_t* src, const uint8_t* up, size_t n) {
  size_t i = 0;
  uint32_t px;
  switch (filter) {
    case 0: std::memcpy(dst, src, n); return;
    case 2:
#if defined(__ARM_NEON)
      for (; i + 16 <= n; i += 16) vst1q_u8(dst + i, vaddq_u8(vld1q_u8(src + i), vld1q_u8(up + i)));
#endif
      for (; i < n; i++) dst[i] = (uint8_t)(src[i] + up[i]);
      return;
#if defined(__ARM_NEON)
    case 1: {
      uint8x8_t a = vdup_n_u8(0);
      for (; i < n; i += Bpp) {
        std::memcpy(&px, src + i, 4);
        a = vadd_u8(a, vreinterpret_u8_u32(vdup_n_u32(px)));
        vst1_lane_u32((uint32_t*)(dst + i), vreinterpret_u32_u8(a), 0);
      }
      return;
    }
    case 3: {
      uint8x8_t a = vdup_n_u8(0);
      for (; i < n; i += Bpp) {
        std::memcpy(&px, up + i, 4);
        const uint8x8_t b = vreinterpret_u8_u32(vdup_n_u32(px));
        std::memcpy(&px, src + i, 4);
        a = vadd_u8(vhadd_u8(a, b), vreinterpret_u8_u32(vdup_n_u32(px)));
        vst1_lane_u32((uint32_t*)(dst + i), vreinterpret_u32_u8(a), 0);
      }
      return;
    }
    case 4: {
      uint8x8_t a = vdup_n_u8(0), c = vdup_n_u8(0);
      for (; i < n; i += Bpp) {
        std::memcpy(&px, up + i, 4);
        const uint8x8_t b = vreinterpret_u8_u32(vdup_n_u32(px));
        const uint16x8_t p1 = vaddl_u8(a, b), pc2 = vaddl_u8(c, c);
        const uint16x8_t pa = vabdl_u8(b, c), pb = vabdl_u8(a, c), pc = vabdq_u16(p1, pc2);
        const uint16x8_t useA = vandq_u16(vcleq_u16(pa, pb), vcleq_u16(pa, pc)), useB = vcleq_u16(pb, pc);
        const uint8x8_t e = vbsl_u8(vmovn_u16(useA), a, vbsl_u8(vmovn_u16(useB), b, c));
        std::memcpy(&px, src + i, 4);
        a = vadd_u8(e, vreinterpret_u8_u32(vdup_n_u32(px)));
        c = b;
        vst1_lane_u32((uint32_t*)(dst + i), vreinterpret_u32_u8(a), 0);
      }
      return;
    }
#else
    case 1:
      for (; i < Bpp; i++) dst[i] = src[i];
      for (; i < n; i++) dst[i] = (uint8_t)(src[i] + dst[i - Bpp]);
      return;
    case 3:
      for (; i < Bpp; i++) dst[i] = (uint8_t)(src[i] + up[i] / 2);
      for (; i < n; i++) dst[i] = (uint8_t)(src[i] + (dst[i - Bpp] + up[i]) / 2);
      return;
    case 4:
      for (; i < Bpp; i++) dst[i] = (uint8_t)(src[i] + up[i]);
      for (; i < n; i++) dst[i] = (uint8_t)(src[i] + Paeth(dst[i - Bpp], up[i], up[i - Bpp]));
      return;
#endif
  }
}

bool TextureLoadPNG(Io::Stream* stream, Texture* outTexture) {
  uint8_t head[33];
  const int64_t start = stream->Position;
  const auto giveUp = [&] {
    stream->Seek(start, Io::Set);
    return false;
  };
  if (stream->Read(head, sizeof head) != (int64_t)sizeof head || std::memcmp(head, "\x89PNG\r\n\x1a\n", 8) != 0 ||
      std::memcmp(head + 12, "IHDR", 4) != 0)
    return giveUp();
  const uint32_t width = Be32(head + 16), height = Be32(head + 20);
  const int type = head[25];
  if (head[24] != 8 || (type != 2 && type != 6) || head[28] != 0 || !width || !height || width > 16384 ||
      height > 32768)
    return giveUp();

  std::vector<uint8_t> file((size_t)(stream->Meta.Size - stream->Position));
  if (stream->Read(file.data(), (int64_t)file.size()) != (int64_t)file.size()) return giveUp();
  // the parts of the compressed data are moved together in place
  size_t packed = 0;
  for (size_t p = 0; p + 12 <= file.size();) {
    const size_t n = Be32(&file[p]);
    if (n > file.size() - p - 12) break;
    if (std::memcmp(&file[p + 4], "IDAT", 4) == 0) {
      std::memmove(&file[packed], &file[p + 8], n);
      packed += n;
    } else if (std::memcmp(&file[p + 4], "IEND", 4) == 0) {
      break;
    } else if (std::memcmp(&file[p + 4], "tRNS", 4) == 0) {
      return giveUp();
    }
    p += n + 12;
  }
  const int bpp = type == 6 ? 4 : 3;
  const size_t row = (size_t)width * bpp;
  std::vector<uint8_t> raw((row + 1) * height + 16);
  thread_local libdeflate_decompressor* const inflater = libdeflate_alloc_decompressor();
  if (!inflater || libdeflate_zlib_decompress(inflater, file.data(), packed, raw.data(), (row + 1) * height, nullptr) !=
                       LIBDEFLATE_SUCCESS)
    return giveUp();
  file = {};

  outTexture->Init(TexFmt_RGBA, (int)width, (int)height);
  uint8_t* out = outTexture->Buffer.data();
  std::vector<uint8_t> lines(2 * (row + 16));
  uint8_t *line = lines.data(), *above = line + row + 16;
  for (uint32_t y = 0; y < height; y++) {
    const uint8_t* src = &raw[(row + 1) * y];
    if (src[0] > 4) return giveUp();
    if (bpp == 4)
      Unfilter<4>(src[0], line, src + 1, above, row);
    else
      Unfilter<3>(src[0], line, src + 1, above, row);
    uint8_t* d = out + (size_t)y * width * 4;
    if (bpp == 4) {
      std::memcpy(d, line, row);
    } else {
      uint32_t x = 0;
#if defined(__ARM_NEON)
      for (; x + 16 <= width; x += 16) {
        const uint8x16x3_t v = vld3q_u8(line + x * 3);
        vst4q_u8(d + x * 4, uint8x16x4_t{{v.val[0], v.val[1], v.val[2], vdupq_n_u8(255)}});
      }
#endif
      for (; x < width; x++) {
        d[x * 4] = line[x * 3];
        d[x * 4 + 1] = line[x * 3 + 1];
        d[x * 4 + 2] = line[x * 3 + 2];
        d[x * 4 + 3] = 255;
      }
    }
    std::swap(line, above);
  }
  return true;
}

}  // namespace TexLoad
}  // namespace Impacto
