#pragma once
// Support for the translated CHAOS;HEAD NOAH (Steam) interface code (noahcode.cpp, generated from the Ghidra
// decompile of the x64 Game_Steam.exe): one block of memory stands for its .rdata / .data sections, so the globals
// keep their relative addresses, and the functions the engine provides keep their names (FUN_14xxxxxxx, shim.cpp).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <type_traits>

#include "../../mem.h"

namespace Impacto {
namespace Noah {

typedef uint8_t undefined;
typedef uint8_t undefined1;
typedef uint16_t undefined2;
// 4 bytes of which Ghidra does not know the type: casts from and to float keep the bits, arithmetic is unsigned
struct undefined4 {
  uint32_t V;
  undefined4() = default;
  template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T> || std::is_enum_v<T>>>
  constexpr undefined4(T v) : V(0) {
    if constexpr (std::is_same_v<T, float>)
      V = __builtin_bit_cast(uint32_t, v);
    else
      V = (uint32_t)v;
  }
  operator uint32_t&() { return V; }
  operator uint32_t() const { return V; }
  explicit operator float() { return __builtin_bit_cast(float, V); }
  explicit operator float() const { return __builtin_bit_cast(float, V); }
};
typedef uint64_t undefined8;
typedef uint8_t byte;
typedef signed char schar;
typedef signed char sbyte;
typedef uint16_t ushort;
typedef uint32_t uint;
typedef uint32_t uint3;
typedef uint64_t ulonglong;
typedef int64_t longlong;
typedef uint64_t code;
typedef void Code();
struct tagRECT {
  int left, top, right, bottom;
};

struct Emu {
  static constexpr uint64_t Base = 0x1401b2000;
  static constexpr uint64_t End = 0x141df4000;
  struct DataRow {
    uint32_t Offset;
    uint8_t Bytes[16];
  };
  static const DataRow InitialData[];
  static const int InitialDataCount;
  struct PointerRow {
    uint32_t Offset, Target;
  };
  static const PointerRow InitialPointers[];
  static const int InitialPointerCount;
  inline static uint8_t* Mem = nullptr;
  template <typename T>
  static T& At(uint64_t address) {
    return *reinterpret_cast<T*>(Mem + (address - Base));
  }
  static void Init();  // allocates the block on the first call and writes the initial data
};

#define ScrWorkP (::Impacto::ScrWork.data())
#define FlagWorkP (::Impacto::FlagWork.data())

// A call argument: Ghidra passes integers for pointers and pointers of other types; convert to what is declared.
template <typename T>
struct ArgOf {
  T V;
  template <typename U>
  operator U() const {
    if constexpr (std::is_same_v<T, U>)
      return V;
    else if constexpr (std::is_pointer_v<T> && std::is_pointer_v<U>)
      return (U)(void*)V;
    else if constexpr (std::is_pointer_v<T> || std::is_pointer_v<U>)
      return (U)(uintptr_t)V;
    else
      return static_cast<U>(V);
  }
};
template <typename T>
inline ArgOf<std::decay_t<T>> Cv(T&& v) {
  return {(std::decay_t<T>)v};
}

// Ghidra's pieces of a value: x._4_4_ is 4 bytes at offset 4
// (7 stands for the upper bytes of a register)
template <int Size>
using SubType =
    std::conditional_t<Size == 1, uint8_t,
                       std::conditional_t<Size == 2, uint16_t, std::conditional_t<Size == 4, uint32_t, uint64_t>>>;
template <int Offset, int Size, typename T>
inline SubType<Size> Sub(const T& v) {
  uint8_t b[16] = {};
  std::memcpy(b, &v, std::min(sizeof(T), sizeof(b)));
  SubType<Size> r;
  std::memcpy(&r, b + Offset, std::min((size_t)Size, sizeof(r)));
  return r;
}
template <int Offset, int Size, typename T, typename U>
inline void SetSub(T& v, U value) {
  std::memcpy(reinterpret_cast<uint8_t*>(&v) + Offset, &value, std::min((size_t)Size, sizeof(U)));
}

inline uint16_t CONCAT11(uint8_t h, uint8_t l) { return (uint16_t)(h << 8 | l); }
inline uint32_t CONCAT21(uint16_t h, uint8_t l) { return (uint32_t)h << 8 | l; }
inline uint32_t CONCAT22(uint16_t h, uint16_t l) { return (uint32_t)h << 16 | l; }
inline uint32_t CONCAT31(uint32_t h, uint8_t l) { return h << 8 | l; }
template <typename A, typename B>
inline uint64_t CONCAT44(A h, B l) {
  uint32_t a = 0, b = 0;
  std::memcpy(&a, &h, 4);
  std::memcpy(&b, &l, 4);
  return (uint64_t)a << 32 | b;
}

inline float XorBits(float a, float b) {
  return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, a) ^ __builtin_bit_cast(uint32_t, b));
}

inline bool SBORROW4(int a, int b) { return (int64_t)a - b != (int)((uint32_t)a - (uint32_t)b); }
template <typename T>
inline uint8_t SUB41(T v, int offset) {
  return (uint8_t)((uint32_t)v >> (8 * offset));
}

typedef int64_t int7;
typedef uint64_t undefined7;
inline uint32_t CONCAT12(uint8_t h, uint16_t l) { return (uint32_t)h << 16 | l; }
inline uint64_t CONCAT71(uint64_t h, uint8_t l) { return h << 8 | l; }
// the voice icon of a backlog entry, cut off at the edges of the list (part of 0x14003db10)
void BacklogVoiceIcon(int y, uint32_t entry, int alpha);

// the expression at p in a script text, its value into *out; p moves behind it (0x14001ea10)
void EvalAt(uint8_t*& p, void* out);
template <typename T, typename U>
inline void EvalText(T*& p, U* out) {
  uint8_t* q = (uint8_t*)p;
  EvalAt(q, out);
  p = (T*)q;
}
template <typename U>
inline void EvalText(uint64_t& p, U* out) {
  uint8_t* q = (uint8_t*)p;
  EvalAt(q, out);
  p = (uint64_t)q;
}
template <typename U>
inline void EvalText(int64_t& p, U* out) {
  EvalText(reinterpret_cast<uint64_t&>(p), out);
}

// position of a message id in the text file of a script buffer
uint32_t MesIndex(uint32_t buffer, uint32_t id);

void _ltoa_s(long value, void* text, size_t size, int base);

// volume and pause of a sound player: noah.cpp reads them from the player object every tick
template <typename... A>
inline void FUN_1400f9bb4(A...) {}
template <typename... A>
inline void FUN_1400fa1d4(A...) {}
template <typename... A>
inline void FUN_1400f91e0(A...) {}
// bounds check failures of the C++ library
template <typename... A>
inline void FUN_1400e5030(A...) {}

}  // namespace Noah
}  // namespace Impacto
