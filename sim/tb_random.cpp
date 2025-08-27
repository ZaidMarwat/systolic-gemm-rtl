// Constrained-random verification of systolic_gemm.
//
//   ./build/tb_random_n4 [seed] [jobs]
//
// Each job draws K, an operand distribution, input gap and output stall behaviour from the
// constraints below, runs through the stream protocol (gemm_driver.h checks the protocol),
// and is scored against the reference GEMM. Functional coverage bins record which corner
// cases were actually exercised; the run fails if any bin was never hit, so a passing run
// means "these situations happened and the design was right in all of them".
#include <cstdlib>
#include <map>
#include <random>
#include <string>

#include TOP_CC
#include "gemm_driver.h"

using namespace tb;
constexpr int N = N_PE;

namespace {
cxxrtl_design::p_systolic__gemm dut;
std::map<std::string, int> cov;  // coverage bin -> hits

void hit(const std::string& bin) { ++cov[bin]; }

std::string k_bin(int K) {
  if (K == 0) return "K=0";
  if (K == 1) return "K=1";
  if (K < N) return "1<K<N";
  if (K == N) return "K=N";
  if (K <= 64) return "N<K<=64";
  return "K>64";
}
}  // namespace

int main(int argc, char** argv) {
  const unsigned seed = argc > 1 ? unsigned(std::atoi(argv[1])) : 1;
  const int jobs = argc > 2 ? std::atoi(argv[2]) : 300;
  std::mt19937 g(seed);
  auto uni = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(g); };
  auto chance = [&](double p) { return std::uniform_real_distribution<double>(0, 1)(g) < p; };

  // Every bin that must be hit for the run to count.
  const char* required[] = {"K=0", "K=1", "K=N", "N<K<=64", "K>64", "ops:uniform", "ops:extreme",
                            "ops:sparse", "ops:all-min", "ops:opposite", "input gaps", "output stalls",
                            "no gaps or stalls", "C>=2^20", "C<=-2^20", "C==0 everywhere"};
  cov["1<K<N"];  // required only when N > 2 (otherwise no such K exists)
  for (const char* r : required) cov[r];

  dut.p_rst.set<bool>(true);
  for (int i = 0; i < 2; ++i) { dut.p_clk.set<bool>(false); dut.step(); dut.p_clk.set<bool>(true); dut.step(); }
  dut.p_rst.set<bool>(false);
  dut.step();

  long total_cycles = 0;
  for (int job = 0; job < jobs; ++job) {
    // K: mostly small, with deliberate weight on the corners.
    int K;
    const int kind = uni(0, 9);
    if (kind == 0) K = 0;
    else if (kind == 1) K = 1;
    else if (kind == 2) K = N;
    else if (kind == 3) K = uni(1, std::max(1, N - 1));
    else if (kind <= 7) K = uni(2, 64);
    else K = uni(65, 600);
    hit(k_bin(K));

    std::vector<int8_t> A(size_t(N) * K), B(size_t(K) * N);
    // ops:opposite was added after the first coverage run reported "C<=-2^20" as a hole:
    // none of the other distributions drive accumulators strongly negative.
    const int ops = uni(0, 4);
    for (auto* v : {&A, &B})
      for (auto& x : *v) {
        switch (ops) {
          case 0: x = int8_t(uni(-128, 127)); break;
          case 1: x = int8_t(chance(0.5) ? -128 : 127); break;
          case 2: x = chance(0.8) ? 0 : int8_t(uni(-128, 127)); break;
          case 3: x = -128; break;
          default: x = (v == &A) ? int8_t(-128) : int8_t(127); break;  // every product = -16256
        }
      }
    static const char* ops_bin[] = {"ops:uniform", "ops:extreme", "ops:sparse", "ops:all-min", "ops:opposite"};
    hit(ops_bin[ops]);

    const bool gaps = chance(0.4), stalls = chance(0.4);
    std::function<int(int)> gap_fn = nullptr, stall_fn = nullptr;
    if (gaps) gap_fn = [&](int) { return chance(0.3) ? uni(1, 4) : 0; };
    if (stalls) stall_fn = [&](int) { return uni(0, 5); };
    if (gaps && K > 0) hit("input gaps");
    if (stalls) hit("output stalls");
    if (!gaps && !stalls) hit("no gaps or stalls");

    JobResult r = run_job(dut, N, K, A, B, gap_fn, stall_fn, 200000);
    total_cycles += r.cycles;
    auto want = ref_gemm(N, K, A, B);
    bool all_zero = true;
    for (size_t x = 0; x < want.size(); ++x) {
      TB_EXPECT_EQ(r.C[x], want[x], "random job result");
      if (want[x] >= (1 << 20)) hit("C>=2^20");
      if (want[x] <= -(1 << 20)) hit("C<=-2^20");
      if (want[x] != 0) all_zero = false;
    }
    if (all_zero) hit("C==0 everywhere");
    if (!r.protocol_ok) break;  // the design is wedged; later jobs would only cascade
  }

  std::printf("N=%d seed=%u jobs=%d cycles=%ld\ncoverage:\n", N, seed, jobs, total_cycles);
  int holes = 0;
  for (auto& kv : cov) {
    // Bins that cannot exist for tiny arrays: no 1<K<N when N <= 2, and K=N is binned as
    // K=1 when N == 1.
    const bool needed = (kv.first != "1<K<N" || N > 2) && (kv.first != "K=N" || N > 1);
    std::printf("  %-20s %6d%s\n", kv.first.c_str(), kv.second, (needed && kv.second == 0) ? "   <-- HOLE" : "");
    if (needed && kv.second == 0) ++holes;
  }
  if (holes) {
    std::printf("%d coverage holes\n", holes);
    ++failures();
  }
  return summary("tb_random");
}
