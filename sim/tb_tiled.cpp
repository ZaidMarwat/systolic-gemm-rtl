// Full GEMMs of arbitrary shape on the N x N accelerator: the host splits C into N x N
// tiles (zero-padding edges), runs one job per tile back to back, and reassembles C.
// Prints CSV (N, M, Ncols, K, cycles, mismatches) for scripts/check_cycle_model.py.
//
//   ./build/tb_tiled_n4 M Ncols K [M Ncols K ...]
#include <cstdlib>
#include <random>

#include TOP_CC
#include "gemm_driver.h"

using namespace tb;
constexpr int N = N_PE;

int main(int argc, char** argv) {
  cxxrtl_design::p_systolic__gemm dut;
  dut.p_rst.set<bool>(true);
  for (int i = 0; i < 2; ++i) { dut.p_clk.set<bool>(false); dut.step(); dut.p_clk.set<bool>(true); dut.step(); }
  dut.p_rst.set<bool>(false);
  dut.step();

  std::mt19937 g(123);
  std::uniform_int_distribution<int> d(-128, 127);
  std::printf("n,m,ncols,k,cycles,mismatches\n");
  int bad = 0;
  for (int a = 1; a + 2 < argc; a += 3) {
    const int M = std::atoi(argv[a]), NC = std::atoi(argv[a + 1]), K = std::atoi(argv[a + 2]);
    std::vector<int8_t> A(size_t(M) * K), B(size_t(K) * NC);
    for (auto& x : A) x = int8_t(d(g));
    for (auto& x : B) x = int8_t(d(g));
    std::vector<int32_t> C(size_t(M) * NC, 0);
    long cycles = 0;
    for (int i0 = 0; i0 < M; i0 += N)
      for (int j0 = 0; j0 < NC; j0 += N) {
        // Tile operands: N rows of A (zero beyond M), N columns of B (zero beyond NC).
        std::vector<int8_t> At(size_t(N) * K, 0), Bt(size_t(K) * N, 0);
        for (int i = 0; i < N && i0 + i < M; ++i)
          for (int k = 0; k < K; ++k) At[size_t(i) * K + k] = A[size_t(i0 + i) * K + k];
        for (int k = 0; k < K; ++k)
          for (int j = 0; j < N && j0 + j < NC; ++j) Bt[size_t(k) * N + j] = B[size_t(k) * NC + j0 + j];
        JobResult r = run_job(dut, N, K, At, Bt);
        cycles += r.cycles;
        for (int i = 0; i < N && i0 + i < M; ++i)
          for (int j = 0; j < N && j0 + j < NC; ++j) C[size_t(i0 + i) * NC + j0 + j] = r.C[size_t(i) * N + j];
      }
    int mismatches = 0;
    for (int i = 0; i < M; ++i)
      for (int j = 0; j < NC; ++j) {
        int64_t s = 0;
        for (int k = 0; k < K; ++k) s += int(A[size_t(i) * K + k]) * int(B[size_t(k) * NC + j]);
        mismatches += (C[size_t(i) * NC + j] != int32_t(s));
      }
    bad += mismatches;
    std::printf("%d,%d,%d,%d,%ld,%d\n", N, M, NC, K, cycles, mismatches);
  }
  return bad == 0 && failures() == 0 ? 0 : 1;
}
