CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
SRC = bridge.cpp ../vp-mov-reference/vp.cpp ../vp-mov-reference/dp4_constants.cpp
.PHONY: test test-capture test-published
$(BUILD):
	mkdir -p "$@"
$(BUILD)/inspect: main.cpp bridge.hpp $(SRC) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) main.cpp $(SRC) $(LDFLAGS) -o "$@"
test: $(BUILD)/inspect
	python3 -B tests.py "$(abspath $(BUILD)/inspect)"
test-capture: $(BUILD)/inspect
	python3 -B tests.py "$(abspath $(BUILD)/inspect)" --actual "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"
test-published: $(BUILD)/inspect
	python3 -B tests.py "$(abspath $(BUILD)/inspect)" --published "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-points
$(BUILD)/point-probe: point_probe.cpp bridge.hpp $(SRC) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) point_probe.cpp $(SRC) $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
VULKAN_LIBS ?= -lvulkan
test-published-points: test-published $(BUILD)/point-probe
	python3 -B point_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" $(if $(OUTPUT_RGBA),"$(OUTPUT_RGBA)")

.PHONY: test-published-triangles
test-published-triangles: test-published $(BUILD)/point-probe
	python3 -B triangle_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-lines
test-published-lines: test-published $(BUILD)/point-probe
	python3 -B line_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-quads
test-published-quads: test-published $(BUILD)/point-probe
	python3 -B quad_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" "$(PRIMITIVES_EXPECTED_PNG)"

.PHONY: test-published-polygons
test-published-polygons: test-published $(BUILD)/point-probe
	python3 -B polygon_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" "$(PRIMITIVES_EXPECTED_PNG)"

.PHONY: test-published-polygon-edges
test-published-polygon-edges: test-published $(BUILD)/point-probe
	python3 -B polygon_edges_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" "$(PRIMITIVES_EXPECTED_PNG)"

.PHONY: test-published-ordered
test-published-ordered: test-published $(BUILD)/point-probe
	python3 -B ordered_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" $(if $(OUTPUT_RGBA),"$(OUTPUT_RGBA)")

.PHONY: test-published-smooth-loop
test-published-smooth-loop: test-published $(BUILD)/point-probe
	python3 -B smooth_probe.py "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" "$(PRIMITIVES_EXPECTED_PNG)" $(if $(OUTPUT_RGBA),"$(OUTPUT_RGBA)")

.PHONY: test-published-ordered13
test-published-ordered13: test-published $(BUILD)/point-probe
	python3 -B ordered_probe.py --include-smooth "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" $(if $(OUTPUT_RGBA),"$(OUTPUT_RGBA)")

.PHONY: test-owned-private-points
$(BUILD)/owned-point-probe: owned_point_probe.cpp point_probe.cpp bridge.hpp $(SRC) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) owned_point_probe.cpp $(SRC) $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
$(BUILD)/private-points-cpu: ../tests/rsx_points_cpu_tests.cpp ../src/rsx_point_renderer.cpp ../include/cellseed/rsx_points_cpu.hpp ../include/cellseed/rsx_point_renderer.hpp ../vp-mov-reference/vp.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) -I../include $(CXXFLAGS) $(COMMON) ../tests/rsx_points_cpu_tests.cpp ../src/rsx_point_renderer.cpp ../vp-mov-reference/vp.cpp $(LDFLAGS) -o "$@"
test-owned-private-points: $(BUILD)/owned-point-probe $(BUILD)/private-points-cpu
	python3 -B owned_point_probe.py "$(abspath $(BUILD)/owned-point-probe)" "$(abspath $(BUILD)/private-points-cpu)" "$(GLSLANG)" "$(SPIRV_VAL)"

.PHONY: test-published-private-points
$(BUILD)/original-point-cpu: original_point_cpu.cpp bridge.hpp $(SRC) ../src/rsx_point_renderer.cpp ../include/cellseed/rsx_points_cpu.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) -I../include $(CXXFLAGS) $(COMMON) original_point_cpu.cpp $(SRC) ../src/rsx_point_renderer.cpp $(LDFLAGS) -o "$@"
test-published-private-points: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-lines
test-published-private-lines: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --lines "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-line-strip
test-published-private-line-strip: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --strip "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-smooth-loop
test-published-private-smooth-loop: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --loop "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-triangles
test-published-private-triangles: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --tris "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-triangle-strip
test-published-private-triangle-strip: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --tri-strip "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-triangle-fan
test-published-private-triangle-fan: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --tri-fan "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-quad-strip
test-published-private-quad-strip: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --quad-strip "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-quads
test-published-private-quads: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --quads "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-polygon-fill
test-published-private-polygon-fill: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --poly-fill "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-polygon-points
test-published-private-polygon-points: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --poly-points "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-polygon-line
test-published-private-polygon-line: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --poly-line "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

.PHONY: test-published-private-polygon-stipple
test-published-private-polygon-stipple: test-published $(BUILD)/original-point-cpu $(BUILD)/point-probe
	python3 -B original_point_cpu.py --poly-stipple "$(abspath $(BUILD)/original-point-cpu)" "$(abspath $(BUILD)/point-probe)" "$(GLSLANG)" "$(SPIRV_VAL)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)"

# Explicit opt-in experimental research, NOT part of normal test or exact
# renderer dispatch. Requires separately supplied pinned original PNG.
.PHONY: test-experimental-smooth-polygon
$(BUILD)/experimental-smooth-polygon-cpu: experimental_polygon_smooth_cpu.cpp bridge.hpp $(SRC) ../src/rsx_point_renderer.cpp ../include/cellseed/rsx_points_cpu.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) -I../include $(CXXFLAGS) $(COMMON) experimental_polygon_smooth_cpu.cpp $(SRC) ../src/rsx_point_renderer.cpp $(LDFLAGS) -o "$@"
test-experimental-smooth-polygon: test-published $(BUILD)/experimental-smooth-polygon-cpu
	python3 -B experimental_polygon_smooth_test.py "$(abspath $(BUILD)/experimental-smooth-polygon-cpu)" "$(CAPTURE_FIFO)" "$(CAPTURE_FP)" "$(CAPTURE_VERTS)" "$(PRIMITIVES_EXPECTED_PNG)"
