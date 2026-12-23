CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic
VP = ../vp-mov-reference/vp.cpp ../vp-mov-reference/dp4_constants.cpp
$(BUILD):
	mkdir -p "$@"
$(BUILD)/worker: worker.cpp $(VP) ../vp-mov-reference/vp.hpp ../vp-mov-reference/dp4_constants.hpp ../vp-mov-reference/io.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) worker.cpp $(VP) $(LDFLAGS) -o $@
VULKAN_LIBS ?= -lvulkan
$(BUILD)/vulkan: vulkan.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) $< $(LDFLAGS) $(VULKAN_LIBS) -o $@

PYTHON ?= python3
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
.PHONY: test-capture test-capture-vulkan
# Inputs are user-supplied 071 diagnostic log and separately obtained pinned
# public static1 ELF / PNG. No captures or upstream assets are in this tree.
test-capture: $(BUILD)/worker
	$(PYTHON) -B capture_reference.py --capture "$(STATIC1_CAPTURE)" --elf "$(STATIC1_ELF)" --png "$(STATIC1_EXPECTED_PNG)" --worker $(BUILD)/worker
test-capture-vulkan: $(BUILD)/worker $(BUILD)/vulkan
	$(PYTHON) -B capture_reference.py --capture "$(STATIC1_CAPTURE)" --elf "$(STATIC1_ELF)" --png "$(STATIC1_EXPECTED_PNG)" --worker $(BUILD)/worker --vulkan $(BUILD)/vulkan "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(OUTPUT_RGBA),--output "$(OUTPUT_RGBA)")
