# cocotb + Icarus Verilog flow (an independent second simulator next to CXXRTL).
#   pip install cocotb numpy && sudo apt-get install iverilog    (or: brew install icarus-verilog)
#   make -C tests/cocotb            N=4 by default; make -C tests/cocotb N=8 SEED=3 JOBS=200
SIM ?= icarus
TOPLEVEL_LANG ?= verilog
N ?= 4
RTL_DIR := $(abspath ../../rtl)
VERILOG_SOURCES := $(RTL_DIR)/pe.v $(RTL_DIR)/skew.v $(RTL_DIR)/systolic_array.v \
                   $(RTL_DIR)/array_core.v $(RTL_DIR)/systolic_gemm.v
COMPILE_ARGS += -Psystolic_gemm.N=$(N)
# cocotb 2.x names, with the 1.x names kept for older installs.
COCOTB_TOPLEVEL := systolic_gemm
COCOTB_TEST_MODULES := test_systolic_gemm
TOPLEVEL := systolic_gemm
MODULE := test_systolic_gemm
export PYTHONPATH := $(abspath ../..):$(PYTHONPATH)

include $(shell cocotb-config --makefiles)/Makefile.sim
