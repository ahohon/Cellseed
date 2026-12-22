CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
VULKAN_LIBS ?= -lvulkan
DEVICE_ARG ?=
INCS = -I../raster-seed/include -I../rsxseed/include -I../rsx-draw-seed/include -I../rsx-draw-seed/tests -I../include -I../vulkan-seed/src
SRC = stream.cpp ../vp-mov-reference/vp.cpp ../textured-triangle-reference/triangle.cpp ../texture-reference/texture.cpp ../rsxseed/src/fifo.cpp ../raster-seed/src/raster.cpp ../rsx-draw-seed/src/draw.cpp ../src/ppu.cpp ../src/memory.cpp
HEADERS = stream.hpp files.hpp ../vp-mov-reference/vp.hpp ../textured-triangle-reference/triangle.hpp ../rsx-draw-seed/include/rsx_draw_seed/draw.hpp ../texture-reference/texture.hpp
.PHONY: test test-vulkan
.DELETE_ON_ERROR:
$(BUILD):
	mkdir -p "$@"
$(BUILD)/%.raw: ../vp-mov-reference/%.hex | $(BUILD)
	python3 -c "from pathlib import Path; import sys; Path(sys.argv[2]).write_bytes(bytes.fromhex(Path(sys.argv[1]).read_text()))" "$<" "$@"
$(BUILD)/stream-check: test.cpp $(HEADERS) $(SRC) fixture.hpp ../textured-triangle-reference/fixtures.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) test.cpp $(SRC) $(LDFLAGS) -o "$@"
$(BUILD)/stream-worker: worker.cpp $(HEADERS) $(SRC) ../vulkan-seed/src/renderer.cpp ../vulkan-seed/src/renderer.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) worker.cpp $(SRC) ../vulkan-seed/src/renderer.cpp $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
test: $(BUILD)/stream-check $(BUILD)/identity.raw $(BUILD)/bound_pos.raw $(BUILD)/original.raw
	"$(BUILD)/stream-check" "$(BUILD)/identity.raw" "$(BUILD)/bound_pos.raw" "$(BUILD)/original.raw" "$(BUILD)/captures"
test-vulkan: test $(BUILD)/stream-worker
	python3 -B integration.py "$(BUILD)/stream-worker" "$(BUILD)/captures" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
RSX_CGC ?= rsx-cgc
.PHONY: test-oracle
test-oracle:
	python3 -B oracle_headers.py "$(RSX_CGC)"
