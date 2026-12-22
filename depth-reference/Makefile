CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
INCS = -I../raster-seed/include -I../rsxseed/include -I../rsx-draw-seed/include -I../rsx-draw-seed/tests -I../include
SRC = depth.cpp ../raster-seed/src/raster.cpp ../rsxseed/src/fifo.cpp ../rsx-draw-seed/src/draw.cpp ../src/ppu.cpp ../src/memory.cpp
HEADERS = depth.hpp fixtures.hpp ../raster-seed/include/raster_seed/raster.hpp ../rsxseed/include/rsxseed/fifo.hpp ../rsx-draw-seed/include/rsx_draw_seed/draw.hpp ../rsx-draw-seed/tests/guest_capture.hpp ../include/cellseed/cpu.hpp
.PHONY: test
test: $(BUILD)/depth-reference
	"$<"
$(BUILD)/depth-reference: tests.cpp $(HEADERS) $(SRC)
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) tests.cpp $(SRC) $(LDFLAGS) -o "$@"

VULKAN_LIBS ?= -lvulkan
DEVICE_ARG ?=
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
.PHONY: test-vulkan
test-vulkan: $(BUILD)/depth-vulkan
	$(MAKE) -C ../vulkan-seed BUILD="$(abspath $(BUILD))/shaders" validate-shaders GLSLANG="$(GLSLANG)" SPIRV_VAL="$(SPIRV_VAL)"
	"$(BUILD)/depth-vulkan" $(DEVICE_ARG) "$(BUILD)/shaders/triangle.vert.spv" "$(BUILD)/shaders/triangle.frag.spv"
$(BUILD)/depth-vulkan: vk_test.cpp $(HEADERS) $(SRC) ../vulkan-seed/src/renderer.cpp ../vulkan-seed/src/renderer.hpp
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) -I../vulkan-seed/src $(CXXFLAGS) $(COMMON) vk_test.cpp $(SRC) ../vulkan-seed/src/renderer.cpp $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
