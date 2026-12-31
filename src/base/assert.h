#pragma once

#ifdef _DEBUG
#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__clang__)
#define __debugbreak() __builtin_debugtrap()
#elif defined(__GNUC__)
#define __debugbreak() __builtin_trap()
#else
#include <cstdlib>
#define __debugbreak() std::abort()
#endif

#define BASEASSERT(v) \
  do {                \
    if (!(v)) {       \
      __debugbreak(); \
    }                 \
  } while (0)
#define BASEASSERTR(v, r) \
  do {                    \
    if (!(v)) {           \
      __debugbreak();     \
      return r;           \
    }                     \
  } while (0)
#else
#define BASEASSERT(v) \
  do {                \
    (void)(v);        \
  } while (0)
#define BASEASSERTR(v, r) \
  do {                    \
    if (!(v)) {           \
      return r;           \
    }                     \
  } while (0)
#endif
