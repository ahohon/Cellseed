CXX ?= c++
CPPFLAGS ?=
CXXFLAGS ?= -O2 -g
LDFLAGS ?=
PYTHON ?= python3
BUILD ?= build
RSXSEED ?= ../rsxseed
RASTERSEED ?= ../raster-seed
CELLSEED ?= ..
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
INCLUDES = -Iinclude -I"$(RSXSEED)/include" -I"$(RASTERSEED)/include"
CORE = src/draw.cpp $(RSXSEED)/src/fifo.cpp $(RASTERSEED)/src/raster.cpp
HEADERS = include/rsx_draw_seed/draw.hpp $(RSXSEED)/include/rsxseed/fifo.hpp $(RASTERSEED)/include/raster_seed/raster.hpp

.PHONY: all test test-guest
all: $(BUILD)/rsx-draw

$(BUILD):
	mkdir -p "$@"

$(BUILD)/rsx-draw: src/main.cpp $(CORE) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCLUDES) $(COMMON) $(CXXFLAGS) src/main.cpp $(CORE) $(LDFLAGS) -o "$@"

$(BUILD)/rsx-draw-tests: tests/test_main.cpp $(CORE) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCLUDES) $(COMMON) $(CXXFLAGS) tests/test_main.cpp $(CORE) $(LDFLAGS) -o "$@"

test: $(BUILD)/rsx-draw-tests $(BUILD)/rsx-draw
	"$(BUILD)/rsx-draw-tests"
	$(PYTHON) tests/cli_test.py "$(BUILD)/rsx-draw"

$(BUILD)/rsx-guest-draw-tests: tests/guest_draw_test.cpp tests/guest_capture.hpp $(CORE) $(HEADERS) $(CELLSEED)/include/cellseed/cpu.hpp $(CELLSEED)/src/ppu.cpp $(CELLSEED)/src/memory.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCLUDES) -I"$(CELLSEED)/include" $(COMMON) $(CXXFLAGS) tests/guest_draw_test.cpp $(CORE) $(CELLSEED)/src/ppu.cpp $(CELLSEED)/src/memory.cpp $(LDFLAGS) -o "$@"

test-guest: $(BUILD)/rsx-guest-draw-tests
	"$(BUILD)/rsx-guest-draw-tests"
