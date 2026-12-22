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

.PHONY: test-rgb565-vulkan
test-rgb565-vulkan: $(BUILD)/texture-vulkan $(BUILD)/rgb565.spv
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/rgb565.spv"
	"$(BUILD)/texture-vulkan" $(DEVICE_ARG) --rgb565 "$(BUILD)/rgb565.spv"
$(BUILD)/rgb565.spv: rgb565.comp
	mkdir -p "$(BUILD)"
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"

.PHONY: test-d1rgb555-vulkan
test-d1rgb555-vulkan: $(BUILD)/texture-vulkan $(BUILD)/d1rgb555.spv
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/d1rgb555.spv"
	"$(BUILD)/texture-vulkan" $(DEVICE_ARG) --d1rgb555 "$(BUILD)/d1rgb555.spv"
$(BUILD)/d1rgb555.spv: d1rgb555.comp
	mkdir -p "$(BUILD)"
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"

.PHONY: test-d8rgb888-vulkan
test-d8rgb888-vulkan: $(BUILD)/texture-vulkan $(BUILD)/d8rgb888.spv
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/d8rgb888.spv"
	"$(BUILD)/texture-vulkan" $(DEVICE_ARG) --d8rgb888 "$(BUILD)/d8rgb888.spv"
$(BUILD)/d8rgb888.spv: d8rgb888.comp
	mkdir -p "$(BUILD)"
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"
