CXX ?= c++
CPPFLAGS ?=
CXXFLAGS ?= -O2 -g
LDFLAGS ?=
VULKAN_LIBS ?= -lvulkan
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
BUILD ?= build
RASTERSEED ?= ../raster-seed
DEVICE_ARG ?=
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror

.PHONY: all test validate-shaders
all: $(BUILD)/offscreen-vk $(BUILD)/triangle.vert.spv $(BUILD)/triangle.frag.spv

$(BUILD):
	mkdir -p "$@"

$(BUILD)/offscreen-vk: src/renderer.hpp src/offscreen.cpp src/renderer.cpp $(RASTERSEED)/src/raster.cpp $(RASTERSEED)/include/raster_seed/raster.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) -I"$(RASTERSEED)/include" $(COMMON) $(CXXFLAGS) src/offscreen.cpp src/renderer.cpp $(RASTERSEED)/src/raster.cpp $(LDFLAGS) $(VULKAN_LIBS) -o "$@"

$(BUILD)/%.spv: shaders/% | $(BUILD)
	"$(GLSLANG)" -V --target-env vulkan1.0 -o "$@" "$<"

test: all
	"$(BUILD)/offscreen-vk" $(DEVICE_ARG) "$(BUILD)/triangle.vert.spv" "$(BUILD)/triangle.frag.spv"

validate-shaders: $(BUILD)/triangle.vert.spv $(BUILD)/triangle.frag.spv
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/triangle.vert.spv"
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/triangle.frag.spv"

RSXDRAW ?= ../rsx-draw-seed
RSX ?= ../rsxseed
CELL ?= ..
GUEST_SOURCES = tests/guest_vulkan.cpp src/renderer.cpp $(RASTERSEED)/src/raster.cpp $(RSXDRAW)/src/draw.cpp $(RSX)/src/fifo.cpp $(CELL)/src/ppu.cpp $(CELL)/src/memory.cpp
GUEST_HEADERS = src/renderer.hpp src/guest_draws.hpp $(RSXDRAW)/tests/guest_capture.hpp $(RSXDRAW)/include/rsx_draw_seed/draw.hpp $(RSX)/include/rsxseed/fifo.hpp $(RASTERSEED)/include/raster_seed/raster.hpp $(CELL)/include/cellseed/cpu.hpp
$(BUILD)/guest-vulkan: $(GUEST_SOURCES) $(GUEST_HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) -Isrc -I"$(RSXDRAW)/tests" -I"$(RSXDRAW)/include" -I"$(CELL)/include" -I"$(RSX)/include" -I"$(RASTERSEED)/include" $(COMMON) $(CXXFLAGS) $(GUEST_SOURCES) $(LDFLAGS) $(VULKAN_LIBS) -o "$@"

.PHONY: test-guest-vulkan
test-guest-vulkan: $(BUILD)/guest-vulkan $(BUILD)/triangle.vert.spv $(BUILD)/triangle.frag.spv
	"$(BUILD)/guest-vulkan" $(DEVICE_ARG) "$(BUILD)/triangle.vert.spv" "$(BUILD)/triangle.frag.spv"
