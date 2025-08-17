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
