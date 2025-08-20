// Small helpers shared by the CXXRTL testbenches.
#pragma once
#include <cstdint>
#include <cstdio>

namespace tb {

inline int& failures() { static int f = 0; return f; }
inline int& checks() { static int c = 0; return c; }

#define TB_EXPECT_EQ(got, want, what)                                                   \
  do {                                                                                  \
    ++tb::checks();                                                                     \
    long long g_ = (long long)(got), w_ = (long long)(want);                            \
    if (g_ != w_) {                                                                     \
      ++tb::failures();                                                                 \
      if (tb::failures() <= 20)                                                         \
        std::printf("    FAIL %s:%d %s: got %lld want %lld\n", __FILE__, __LINE__, what, g_, w_); \
    }                                                                                   \
  } while (0)

inline int summary(const char* name) {
  std::printf("%s: %d checks, %d failures\n", name, checks(), failures());
  return failures() == 0 ? 0 : 1;
}

// Sign-extend the low `bits` bits of v.
inline int32_t sext(uint32_t v, int bits) {
  const uint32_t m = 1u << (bits - 1);
  v &= (bits == 32) ? 0xffffffffu : ((1u << bits) - 1);
  return int32_t((v ^ m) - m);
}

}  // namespace tb

#include <cxxrtl/cxxrtl.h>

namespace tb {

// Write `bits` bits of x at lane position `lane` of a packed CXXRTL value.
template <size_t W>
void set_lane(cxxrtl::value<W>& v, int lane, int bits, uint32_t x) {
  for (int b = 0; b < bits; ++b) {
    const size_t pos = size_t(lane) * bits + b;
    const uint32_t mask = 1u << (pos % 32);
    if ((x >> b) & 1u) v.data[pos / 32] |= mask;
    else v.data[pos / 32] &= ~mask;
  }
}

// Read a 32-bit lane (lanes are 32-bit aligned, so it is exactly one CXXRTL chunk).
template <size_t W>
int32_t get_lane32(const cxxrtl::value<W>& v, int lane) {
  return int32_t(v.data[lane]);
}

}  // namespace tb
