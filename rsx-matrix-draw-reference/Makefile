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
