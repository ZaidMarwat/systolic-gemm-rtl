// Directed end-to-end tests of systolic_gemm (controller + array) through its streams.
#include <random>

#include TOP_CC
#include "gemm_driver.h"

using namespace tb;
constexpr int N = N_PE;

namespace {
cxxrtl_design::p_systolic__gemm dut;

void check_job(const char* name, int K, const std::vector<int8_t>& A, const std::vector<int8_t>& B,
               std::function<int(int)> gap = nullptr, std::function<int(int)> stall = nullptr) {
  JobResult r = run_job(dut, N, K, A, B, gap, stall);
  auto want = ref_gemm(N, K, A, B);
  for (size_t x = 0; x < want.size(); ++x) TB_EXPECT_EQ(r.C[x], want[x], name);
  std::printf("  %-14s K=%-4d cycles=%ld\n", name, K, r.cycles);
}

std::vector<int8_t> rand_vec(size_t n, std::mt19937& g) {
  std::uniform_int_distribution<int> d(-128, 127);
  std::vector<int8_t> v(n);
  for (auto& x : v) x = int8_t(d(g));
  return v;
}
}  // namespace

int main() {
  dut.p_rst.set<bool>(true);
  for (int i = 0; i < 2; ++i) { dut.p_clk.set<bool>(false); dut.step(); dut.p_clk.set<bool>(true); dut.step(); }
  dut.p_rst.set<bool>(false);
  dut.step();

  std::mt19937 g(7);
  std::printf("N=%d\n", N);
  for (int K : {1, N, 37}) check_job("random", K, rand_vec(size_t(N) * K, g), rand_vec(size_t(K) * N, g));
  check_job("k_len=0", 0, {}, {});
  {
    const int K = 12;
    check_job("input gaps", K, rand_vec(size_t(N) * K, g), rand_vec(size_t(K) * N, g),
              [](int k) { return k % 3; });
  }
  {
    const int K = 5;
    check_job("backpressure", K, rand_vec(size_t(N) * K, g), rand_vec(size_t(K) * N, g), nullptr,
              [](int r) { return 2 * r + 1; });
  }
  {  // a job right after a different one must not see stale accumulators
    const int K = 3;
    check_job("back-to-back", K, std::vector<int8_t>(size_t(N) * K, 1), std::vector<int8_t>(size_t(K) * N, -1));
  }
  return summary("tb_top");
}
