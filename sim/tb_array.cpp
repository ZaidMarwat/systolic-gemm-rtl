// Directed tests for array_core (skew buffers + N x N systolic array), N set at compile
// time (-DN_PE=...), simulated with CXXRTL. Each test streams K beats, waits for the array
// to drain, and compares every accumulator with a C++ reference GEMM.
#include <random>
#include <vector>

#include ARRAY_CC  // the generated C++ model, chosen by the Makefile
#include "tb_common.h"

using namespace tb;
constexpr int N = N_PE;
#ifndef DRAIN_SLACK
#define DRAIN_SLACK 0  // set to -1 to check that one cycle less than 2N-2 is NOT enough
#endif

namespace {
cxxrtl_design::p_array__core dut;
long cycles = 0;

void tick() {
  dut.p_clk.set<bool>(false);
  dut.step();
  dut.p_clk.set<bool>(true);
  dut.step();
  // CXXRTL's step() can return before re-evaluating outputs that are combinational
  // functions of registers (here the flattened `acc` bus), so without this extra eval the
  // testbench reads values one cycle stale. Milestone 02 did exactly that and reported a
  // 2N-1 drain latency; the true figure is 2N-2.
  dut.step();
  ++cycles;
}

void idle() {
  dut.p_a__v.set<bool>(false);
  dut.p_b__v.set<bool>(false);
  dut.p_clear.set<bool>(false);
}

// Runs one tile. A is N x K, B is K x N, both row-major int8. `gaps` lists, for each beat,
// how many idle cycles to insert before it (valid low), to check that bubbles are harmless.
void run_and_check(const char* name, int K, const std::vector<int8_t>& A, const std::vector<int8_t>& B,
                   const std::vector<int>& gaps = {}) {
  idle();
  dut.p_clear.set<bool>(true);
  tick();
  dut.p_clear.set<bool>(false);
  for (int k = 0; k < K; ++k) {
    for (int g = 0; g < (gaps.empty() ? 0 : gaps[k]); ++g) { idle(); tick(); }
    for (int i = 0; i < N; ++i) set_lane(dut.p_a__vec, i, 8, uint8_t(A[i * K + k]));
    for (int j = 0; j < N; ++j) set_lane(dut.p_b__vec, j, 8, uint8_t(B[k * N + j]));
    dut.p_a__v.set<bool>(true);
    dut.p_b__v.set<bool>(true);
    tick();
  }
  idle();
  for (int c = 0; c < 2 * N - 2 + DRAIN_SLACK; ++c) tick();  // drain: (N-1) skew + (N-1) hops
  for (int i = 0; i < N; ++i)
    for (int j = 0; j < N; ++j) {
      int64_t want = 0;
      for (int k = 0; k < K; ++k) want += int(A[i * K + k]) * int(B[k * N + j]);
      TB_EXPECT_EQ(get_lane32(dut.p_acc, i * N + j), want, name);
    }
}

}  // namespace

int main() {
  dut.p_rst.set<bool>(true);
  idle();
  tick();
  tick();
  dut.p_rst.set<bool>(false);

  {  // A = I (N x N), so C = B
    const int K = N;
    std::vector<int8_t> A(N * K, 0), B(K * N);
    for (int i = 0; i < N; ++i) A[i * K + i] = 1;
    for (int x = 0; x < K * N; ++x) B[x] = int8_t(x - 7);
    run_and_check("identity", K, A, B);
  }
  std::mt19937 rng(1);
  std::uniform_int_distribution<int> d(-128, 127);
  for (int K : {1, 2, N, 17, 64}) {
    std::vector<int8_t> A(N * K), B(K * N);
    for (auto& x : A) x = int8_t(d(rng));
    for (auto& x : B) x = int8_t(d(rng));
    run_and_check("random", K, A, B);
  }
  {  // all -128: the largest positive accumulator per beat
    const int K = 50;
    std::vector<int8_t> A(N * K, -128), B(K * N, -128);
    run_and_check("extremes", K, A, B);
  }
  {  // bubbles: idle cycles between beats must not change the result
    const int K = 9;
    std::vector<int8_t> A(N * K), B(K * N);
    for (auto& x : A) x = int8_t(d(rng));
    for (auto& x : B) x = int8_t(d(rng));
    run_and_check("bubbles", K, A, B, {0, 1, 0, 3, 0, 0, 2, 5, 1});
  }
  {  // back-to-back tiles: clear must fully reset the previous result
    const int K = 3;
    std::vector<int8_t> A(N * K, 1), B(K * N, 2);
    run_and_check("after-clear", K, A, B);
  }
  std::printf("N=%d, %ld cycles simulated\n", N, cycles);
  return summary("tb_array");
}
