CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
INCS = -I../raster-seed/include -I../rsxseed/include -I../rsx-draw-seed/include -I../rsx-draw-seed/tests -I../include -I../vulkan-seed/src
SRC = pass.cpp ../textured-triangle-reference/triangle.cpp ../depth-reference/depth.cpp ../texture-reference/texture.cpp ../rsxseed/src/fifo.cpp ../raster-seed/src/raster.cpp ../rsx-draw-seed/src/draw.cpp ../src/ppu.cpp ../src/memory.cpp
HEADERS = pass.hpp fixtures.hpp ../textured-triangle-reference/triangle.hpp ../textured-triangle-reference/fixtures.hpp ../depth-reference/depth.hpp ../depth-reference/fixtures.hpp ../texture-reference/texture.hpp ../texture-reference/fixtures.hpp ../rsx-draw-seed/include/rsx_draw_seed/draw.hpp ../rsx-draw-seed/tests/guest_capture.hpp ../include/cellseed/cpu.hpp ../rsxseed/include/rsxseed/fifo.hpp ../raster-seed/include/raster_seed/raster.hpp
VULKAN_LIBS ?= -lvulkan
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
DEVICE_ARG ?=
.PHONY: test test-vulkan
test: $(BUILD)/combined-reference
	"$<"
$(BUILD)/combined-reference: test.cpp $(HEADERS) $(SRC)
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) test.cpp $(SRC) $(LDFLAGS) -o "$@"
$(BUILD)/%.spv: ../textured-triangle-reference/%
	mkdir -p "$(BUILD)"
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"
$(BUILD)/combined-vulkan: vk_test.cpp $(HEADERS) $(SRC) ../vulkan-seed/src/renderer.cpp ../vulkan-seed/src/renderer.hpp
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) vk_test.cpp $(SRC) ../vulkan-seed/src/renderer.cpp $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
test-vulkan: $(BUILD)/combined-vulkan $(BUILD)/textured.vert.spv $(BUILD)/textured.frag.spv
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/textured.vert.spv"
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/textured.frag.spv"
	"$(BUILD)/combined-vulkan" $(DEVICE_ARG) "$(BUILD)/textured.vert.spv" "$(BUILD)/textured.frag.spv"
