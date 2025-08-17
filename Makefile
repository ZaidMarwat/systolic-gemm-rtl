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

.PHONY: all test lint pytest clean
all: test

$(BUILD):
	mkdir -p $@

# Static checks: elaborate the design, reject undriven/multiply-driven nets and latches.
lint: | $(BUILD)
	$(YOSYS) -q -p "read_verilog -defer $(RTL); hierarchy -check -top pe; proc; check -assert" \
	  > $(BUILD)/lint.log && echo "lint: pe OK"

$(BUILD)/pe.cc: rtl/pe.v | $(BUILD)
	$(YOSYS) -q -p "read_verilog rtl/pe.v; hierarchy -top pe; proc; write_cxxrtl $@"

$(BUILD)/tb_pe: sim/tb_pe.cpp sim/tb_common.h $(BUILD)/pe.cc
	$(CXX) $(TBFLAGS) sim/tb_pe.cpp -o $@

pytest:
	$(PYTHON) -m unittest discover -s tests -p 'test_*.py' -t .

test: lint $(BUILD)/tb_pe pytest
	./$(BUILD)/tb_pe

clean:
	rm -rf $(BUILD)
