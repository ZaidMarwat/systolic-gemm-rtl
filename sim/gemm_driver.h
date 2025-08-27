// Drives one job through systolic_gemm's start / input-stream / output-stream protocol and
// checks the protocol on the way. Templated on the CXXRTL model so any N can use it.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

#include "tb_common.h"

namespace tb {

struct JobResult {
  std::vector<int32_t> C;  // N x N, row-major
  long cycles = 0;         // from the start pulse to the done pulse, inclusive
  bool protocol_ok = true;
};

// in_gap(k): idle cycles (in_valid low) before beat k. out_stall(r): cycles out_ready is
// held low while row r is presented.
template <class Dut>
JobResult run_job(Dut& dut, int N, int K, const std::vector<int8_t>& A, const std::vector<int8_t>& B,
                  std::function<int(int)> in_gap = nullptr, std::function<int(int)> out_stall = nullptr,
                  long timeout = 1000000) {
  JobResult res;
  res.C.assign(size_t(N) * N, 0);
  auto tick = [&] {
    dut.p_clk.template set<bool>(false);
    dut.step();
    dut.p_clk.template set<bool>(true);
    dut.step();
    dut.step();  // re-evaluate outputs derived from registers (see tb_array.cpp tick())
    ++res.cycles;
  };
  auto proto = [&](bool cond, const char* what) {
    if (!cond) {
      res.protocol_ok = false;
      TB_EXPECT_EQ(0, 1, what);
    }
  };
  proto(!dut.p_busy.template get<bool>(), "idle before start");
  dut.p_k__len.template set<uint32_t>(uint32_t(K));
  dut.p_start.template set<bool>(true);
  dut.p_in__valid.template set<bool>(false);
  dut.p_out__ready.template set<bool>(false);
  tick();
  dut.p_start.template set<bool>(false);

  int k = 0, gap_left = (K > 0 && in_gap) ? in_gap(0) : 0;
  int rows_seen = 0, stall_left = out_stall ? out_stall(0) : 0, done_pulses = 0;
  while (res.cycles < timeout) {
    // Present the next beat unless we are in a gap.
    const bool offer = k < K && gap_left == 0;
    if (offer) {
      for (int i = 0; i < N; ++i) set_lane(dut.p_a__vec, i, 8, uint8_t(A[size_t(i) * K + k]));
      for (int j = 0; j < N; ++j) set_lane(dut.p_b__vec, j, 8, uint8_t(B[size_t(k) * N + j]));
    }
    dut.p_in__valid.template set<bool>(offer);
    dut.p_out__ready.template set<bool>(stall_left == 0);
    dut.step();  // settle combinational outputs (in_ready, out_valid, out_row) for this cycle

    const bool in_fire = offer && dut.p_in__ready.template get<bool>();
    const bool out_fire = dut.p_out__valid.template get<bool>() && stall_left == 0;
    if (out_fire) {
      const int r = int(dut.p_out__row__idx.template get<uint32_t>());
      proto(r == rows_seen, "rows arrive in order");
      for (int j = 0; j < N; ++j) res.C[size_t(r) * N + j] = get_lane32(dut.p_out__row, j);
      ++rows_seen;
      stall_left = (out_stall && rows_seen < N) ? out_stall(rows_seen) : 0;
    } else if (dut.p_out__valid.template get<bool>() && stall_left > 0) {
      --stall_left;
    }
    // in_ready may only be high while beats are still owed. A design that raises it later
    // would silently drop extra beats from a misbehaving upstream (found by mutation testing).
    if (dut.p_in__ready.template get<bool>()) proto(k < K, "in_ready only while beats are owed");
    if (in_fire) {
      ++k;
      gap_left = (k < K && in_gap) ? in_gap(k) : 0;
    } else if (k < K && gap_left > 0) {
      --gap_left;
    }
    tick();
    if (dut.p_done.template get<bool>()) {
      ++done_pulses;
      break;
    }
  }
  proto(done_pulses == 1, "done pulses once");
  proto(k == K, "all beats accepted");
  proto(rows_seen == N, "all rows delivered");
  dut.p_in__valid.template set<bool>(false);
  dut.p_out__ready.template set<bool>(false);
  dut.step();
  proto(!dut.p_busy.template get<bool>(), "idle after done");
  return res;
}

inline std::vector<int32_t> ref_gemm(int N, int K, const std::vector<int8_t>& A, const std::vector<int8_t>& B) {
  std::vector<int32_t> C(size_t(N) * N, 0);
  for (int i = 0; i < N; ++i)
    for (int j = 0; j < N; ++j) {
      int64_t s = 0;
      for (int k = 0; k < K; ++k) s += int(A[size_t(i) * K + k]) * int(B[size_t(k) * N + j]);
      C[size_t(i) * N + j] = int32_t(s);
    }
  return C;
}

}  // namespace tb
