CXX ?= c++
CPPFLAGS ?=
CXXFLAGS ?= -O2 -g
LDFLAGS ?=
PYTHON ?= python3
BUILD ?= build
CELLSEED ?= ..
RSXSEED ?= ../rsxseed

COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
INCLUDES = -Iinclude -I"$(CELLSEED)/include" -I"$(RSXSEED)/include"
CORE = $(CELLSEED)/src/ppu.cpp $(CELLSEED)/src/memory.cpp $(RSXSEED)/src/fifo.cpp $(RSXSEED)/src/headless.cpp
HEADERS = include/bridge_seed/demo.hpp $(CELLSEED)/include/cellseed/cpu.hpp \
    $(RSXSEED)/include/rsxseed/fifo.hpp $(RSXSEED)/include/rsxseed/headless.hpp

.PHONY: all test
all: $(BUILD)/bridge-demo

$(BUILD):
	mkdir -p "$@"

$(BUILD)/bridge-demo: src/main.cpp src/demo.cpp $(CORE) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCLUDES) $(COMMON) $(CXXFLAGS) src/main.cpp src/demo.cpp $(CORE) $(LDFLAGS) -o "$@"

$(BUILD)/bridge-tests: tests/test_demo.cpp src/demo.cpp $(CORE) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCLUDES) $(COMMON) $(CXXFLAGS) tests/test_demo.cpp src/demo.cpp $(CORE) $(LDFLAGS) -o "$@"

test: $(BUILD)/bridge-tests $(BUILD)/bridge-demo
	"$(BUILD)/bridge-tests"
	$(PYTHON) tests/cli_test.py "$(BUILD)/bridge-demo"
