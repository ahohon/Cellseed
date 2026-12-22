CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
PYTHON ?= python3
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
INCS = -I../raster-seed/include -I../rsxseed/include -I../rsx-draw-seed/include -I../rsx-draw-seed/tests -I../include
SRC = texture.cpp ../rsxseed/src/fifo.cpp
HDR = texture.hpp fixtures.hpp ../rsxseed/include/rsxseed/fifo.hpp ../raster-seed/include/raster_seed/raster.hpp
PPU = ../src/ppu.cpp ../src/memory.cpp
.PHONY: test
test: $(BUILD)/texture-reference $(BUILD)/texture-probe
	"$<"
	$(PYTHON) cli_test.py "$(BUILD)/texture-probe"
$(BUILD)/texture-probe: probe.cpp $(HDR) $(SRC)
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) probe.cpp $(SRC) $(LDFLAGS) -o "$@"
$(BUILD)/texture-reference: tests.cpp $(HDR) $(SRC) $(PPU) ../depth-reference/fixtures.hpp ../rsx-draw-seed/tests/guest_capture.hpp
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) tests.cpp $(SRC) $(PPU) $(LDFLAGS) -o "$@"

VULKAN_LIBS ?= -lvulkan
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
DEVICE_ARG ?=
.PHONY: test-vulkan
test-vulkan: $(BUILD)/texture-vulkan $(BUILD)/nearest.spv
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/nearest.spv"
	"$(BUILD)/texture-vulkan" $(DEVICE_ARG) "$(BUILD)/nearest.spv"
$(BUILD)/nearest.spv: nearest.comp
	mkdir -p "$(BUILD)"
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"
$(BUILD)/texture-vulkan: vk_test.cpp $(HDR) $(SRC) $(PPU) ../depth-reference/fixtures.hpp ../rsx-draw-seed/tests/guest_capture.hpp
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) vk_test.cpp $(SRC) $(PPU) $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
