# Simulation uses Yosys CXXRTL: Yosys translates the Verilog to C++, which is compiled
# together with a C++ testbench. Works with a native `yosys` or the pip package
# `yowasp-yosys` (pip install yowasp-yosys), so no Verilog simulator install is needed.
YOSYS      ?= $(shell command -v yosys 2>/dev/null || echo yowasp-yosys)
CXX        ?= c++
PYTHON     ?= python3
CXXRTL_INC := $(shell scripts/cxxrtl_include.sh)
TBFLAGS    := -std=c++14 -O1 -I$(CXXRTL_INC) -I. -Isim -w
BUILD      := build
RTL        := $(wildcard rtl/*.v)
# Odd and even array sizes, including the degenerate 1x1 array.
ARRAY_SIZES := 1 3 4 8

.PHONY: all test lint pytest random mutate cycles synth clean
.SECONDARY:  # keep generated C++ models between runs
all: test

$(BUILD):
	mkdir -p $@

# Static checks: elaborate the design, reject undriven/multiply-driven nets and latches.
lint: | $(BUILD)
	@for top in pe array_core systolic_gemm; do \
	  $(YOSYS) -q -p "read_verilog -defer $(RTL); hierarchy -check -top $$top; proc; check -assert" \
	    > $(BUILD)/lint_$$top.log 2>&1 && echo "lint: $$top OK" || { cat $(BUILD)/lint_$$top.log; exit 1; }; \
	done

$(BUILD)/pe.cc: rtl/pe.v | $(BUILD)
	$(YOSYS) -q -p "read_verilog rtl/pe.v; hierarchy -top pe; proc; write_cxxrtl $@"

$(BUILD)/tb_pe: sim/tb_pe.cpp sim/tb_common.h $(BUILD)/pe.cc
	$(CXX) $(TBFLAGS) sim/tb_pe.cpp -o $@

# array_core for a given N: build/array_core_n<N>.cc and build/tb_array_n<N>
$(BUILD)/array_core_n%.cc: $(RTL) | $(BUILD)
	$(YOSYS) -q -p "read_verilog $(RTL); hierarchy -top array_core -chparam N $*; proc; flatten; write_cxxrtl $@" 2>/dev/null

$(BUILD)/tb_array_n%: sim/tb_array.cpp sim/tb_common.h $(BUILD)/array_core_n%.cc
	$(CXX) $(TBFLAGS) -DN_PE=$* -DARRAY_CC='"build/array_core_n$*.cc"' sim/tb_array.cpp -o $@

$(BUILD)/systolic_gemm_n%.cc: $(RTL) | $(BUILD)
	$(YOSYS) -q -p "read_verilog $(RTL); hierarchy -top systolic_gemm -chparam N $*; proc; flatten; write_cxxrtl $@" 2>/dev/null

$(BUILD)/tb_top_n%: sim/tb_top.cpp sim/gemm_driver.h sim/tb_common.h $(BUILD)/systolic_gemm_n%.cc
	$(CXX) $(TBFLAGS) -DN_PE=$* -DTOP_CC='"build/systolic_gemm_n$*.cc"' sim/tb_top.cpp -o $@

$(BUILD)/tb_random_n%: sim/tb_random.cpp sim/gemm_driver.h sim/tb_common.h $(BUILD)/systolic_gemm_n%.cc
	$(CXX) $(TBFLAGS) -DN_PE=$* -DTOP_CC='"build/systolic_gemm_n$*.cc"' sim/tb_random.cpp -o $@

# Constrained random, several seeds per size. SEEDS/JOBS can be overridden.
SEEDS ?= 1 2 3
JOBS  ?= 300
random: $(addprefix $(BUILD)/tb_random_n,$(ARRAY_SIZES))
	@for n in $(ARRAY_SIZES); do for s in $(SEEDS); do \
	  ./$(BUILD)/tb_random_n$$n $$s $(JOBS) | tail -1 | sed "s/^/N=$$n seed=$$s: /" ; \
	  ./$(BUILD)/tb_random_n$$n $$s $(JOBS) > /dev/null || exit 1; done; done

$(BUILD)/tb_tiled_n%: sim/tb_tiled.cpp sim/gemm_driver.h sim/tb_common.h $(BUILD)/systolic_gemm_n%.cc
	$(CXX) $(TBFLAGS) -DN_PE=$* -DTOP_CC='"build/systolic_gemm_n$*.cc"' sim/tb_tiled.cpp -o $@

# Tiled GEMMs of many shapes; cycle counts must equal model/cycles.py exactly.
cycles: $(addprefix $(BUILD)/tb_tiled_n,$(ARRAY_SIZES))
	$(PYTHON) scripts/check_cycle_model.py

# Generic-gate synthesis: area (cell count) and logic depth vs N -> results/synth.md
synth:
	$(PYTHON) scripts/synth_report.py 1 2 4 8 | tee results/synth.md

mutate:
	$(PYTHON) scripts/mutation_test.py 4 1 150

pytest:
	$(PYTHON) -m unittest discover -s tests -p 'test_*.py' -t .

test: lint $(BUILD)/tb_pe $(addprefix $(BUILD)/tb_array_n,$(ARRAY_SIZES)) \
      $(addprefix $(BUILD)/tb_top_n,$(ARRAY_SIZES)) pytest
	./$(BUILD)/tb_pe
	@for n in $(ARRAY_SIZES); do ./$(BUILD)/tb_array_n$$n || exit 1; done
	@for n in $(ARRAY_SIZES); do ./$(BUILD)/tb_top_n$$n || exit 1; done
	@$(MAKE) --no-print-directory random SEEDS=1 JOBS=200
	@$(MAKE) --no-print-directory cycles | tail -1

clean:
	rm -rf $(BUILD)
