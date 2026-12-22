CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
INCS = -I../raster-seed/include -I../rsxseed/include -I../rsx-draw-seed/include -I../rsx-draw-seed/tests -I../include -I../vulkan-seed/src
SRC = triangle.cpp ../texture-reference/texture.cpp ../rsxseed/src/fifo.cpp ../raster-seed/src/raster.cpp ../rsx-draw-seed/src/draw.cpp ../src/ppu.cpp ../src/memory.cpp
HEADERS = triangle.hpp fixtures.hpp ../texture-reference/texture.hpp ../texture-reference/fixtures.hpp ../rsx-draw-seed/include/rsx_draw_seed/draw.hpp ../rsx-draw-seed/tests/guest_capture.hpp ../include/cellseed/cpu.hpp ../rsxseed/include/rsxseed/fifo.hpp ../raster-seed/include/raster_seed/raster.hpp
.PHONY: test
test: $(BUILD)/textured-triangle
	"$<"
$(BUILD)/textured-triangle: tests.cpp $(HEADERS) $(SRC)
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) tests.cpp $(SRC) $(LDFLAGS) -o "$@"
VULKAN_LIBS ?= -lvulkan
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
DEVICE_ARG ?=
.PHONY: test-vulkan
test-vulkan: $(BUILD)/textured-vk $(BUILD)/textured.vert.spv $(BUILD)/textured.frag.spv
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/textured.vert.spv"
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$(BUILD)/textured.frag.spv"
	"$(BUILD)/textured-vk" $(DEVICE_ARG) "$(BUILD)/textured.vert.spv" "$(BUILD)/textured.frag.spv"
$(BUILD)/%.spv: %
	mkdir -p "$(BUILD)"
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"
$(BUILD)/textured-vk: vk_test.cpp $(HEADERS) $(SRC) ../vulkan-seed/src/renderer.cpp ../vulkan-seed/src/renderer.hpp
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) vk_test.cpp $(SRC) ../vulkan-seed/src/renderer.cpp $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
