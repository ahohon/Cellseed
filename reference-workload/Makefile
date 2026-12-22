CXX ?= c++
PYTHON ?= python3
CELLSEED ?= ..
BUILD ?= build
CXXFLAGS ?= -O2 -g
S = $(CELLSEED)
CORE = $(S)/rsx-draw-seed/src/draw.cpp $(S)/rsxseed/src/fifo.cpp $(S)/raster-seed/src/raster.cpp $(S)/src/ppu.cpp $(S)/src/memory.cpp
INCLUDE = -I$(S)/include -I$(S)/rsx-draw-seed/tests -I$(S)/rsx-draw-seed/include -I$(S)/rsxseed/include -I$(S)/raster-seed/include
HEADERS = $(S)/rsx-draw-seed/tests/guest_capture.hpp $(S)/include/cellseed/cpu.hpp $(S)/rsx-draw-seed/include/rsx_draw_seed/draw.hpp $(S)/rsxseed/include/rsxseed/fifo.hpp $(S)/raster-seed/include/raster_seed/raster.hpp
.PHONY: all test
all: $(BUILD)/reference-workload
$(BUILD)/reference-workload: reference.cpp $(CORE) $(HEADERS)
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) -std=c++20 $(INCLUDE) $(CXXFLAGS) -Wall -Wextra -Wpedantic -Werror $< $(CORE) $(LDFLAGS) -o "$@"
test: all
	"$(BUILD)/reference-workload" selftest
	$(PYTHON) test_pipeline.py "$(BUILD)/reference-workload"
