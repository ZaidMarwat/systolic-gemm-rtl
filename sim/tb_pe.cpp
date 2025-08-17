// Directed tests for rtl/pe.v, simulated with Yosys CXXRTL (C++ generated from the Verilog).
#include "build/pe.cc"
#include "tb_common.h"

using namespace tb;

namespace {
cxxrtl_design::p_pe dut;

void tick() {  // one full clock cycle: inputs set before the rising edge
  dut.p_clk.set<bool>(false);
  dut.step();
  dut.p_clk.set<bool>(true);
  dut.step();
}
void drive(int a, bool av, int b, bool bv, bool clear = false) {
  dut.p_a__in.set<uint8_t>(uint8_t(a));
  dut.p_a__vin.set<bool>(av);
  dut.p_b__in.set<uint8_t>(uint8_t(b));
  dut.p_b__vin.set<bool>(bv);
  dut.p_clear.set<bool>(clear);
}
int32_t acc() { return int32_t(dut.p_acc.get<uint32_t>()); }
}  // namespace

int main() {
  dut.p_rst.set<bool>(true);
  drive(0, false, 0, false);
  tick();
  dut.p_rst.set<bool>(false);
  TB_EXPECT_EQ(acc(), 0, "acc after reset");

  // Accumulates a*b only when both operands are valid.
  drive(3, true, 4, true); tick();       // +12
  drive(5, true, 7, false); tick();      // b invalid: no change
  drive(5, false, 7, true); tick();      // a invalid: no change
  drive(-2, true, 6, true); tick();      // -12
  drive(-128, true, -128, true); tick(); // +16384: most positive product
  TB_EXPECT_EQ(acc(), 16384, "signed accumulate with valid gating");
  drive(-128, true, 127, true); tick();  // -16256: most negative product
  TB_EXPECT_EQ(acc(), 128, "most negative product");

  // Operands pass through with exactly one cycle of latency, valid bits included.
  drive(-7, true, 9, false); tick();
  TB_EXPECT_EQ(sext(dut.p_a__out.get<uint8_t>(), 8), -7, "a passes through");
  TB_EXPECT_EQ(dut.p_a__vout.get<bool>(), 1, "a valid passes through");
  TB_EXPECT_EQ(sext(dut.p_b__out.get<uint8_t>(), 8), 9, "b passes through");
  TB_EXPECT_EQ(dut.p_b__vout.get<bool>(), 0, "b valid passes through");

  // clear wins over a valid pair in the same cycle.
  drive(10, true, 10, true, true); tick();
  TB_EXPECT_EQ(acc(), 0, "clear");

  // Long run: K = 1000 extreme products must not overflow 32 bits.
  for (int k = 0; k < 1000; ++k) { drive(-128, true, -128, true); tick(); }
  TB_EXPECT_EQ(acc(), 16384 * 1000, "1000 accumulations");
  return summary("tb_pe");
}
