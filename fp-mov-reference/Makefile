CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
VULKAN_LIBS ?= -lvulkan
RSX_CGC ?= rsx-cgc
DEVICE_ARG ?=
INCLUDES = -I../raster-seed/include -I../vulkan-seed/src -I../rsxseed/include
SRC = worker.cpp ../vp-mov-reference/vp.cpp ../vulkan-seed/src/renderer.cpp ../texture-reference/texture.cpp ../rsxseed/src/fifo.cpp
TEX_HDR = ../texture-reference/texture.hpp ../rsxseed/include/rsxseed/fifo.hpp
HDR = ../vp-mov-reference/vp.hpp ../vulkan-seed/src/renderer.hpp ../raster-seed/include/raster_seed/raster.hpp
.PHONY: test test-vulkan test-oracle captures
.DELETE_ON_ERROR:
test:
	python3 -B tests.py
	python3 -B test_tex.py
	python3 -B test_mul.py
	python3 -B test_precision_policy.py
	python3 -B test_add.py
	python3 -B test_rgb565.py
	python3 -B test_d1rgb555.py
	python3 -B test_d8rgb888.py
	python3 -B test_dp3.py
	python3 -B test_half_constant.py
$(BUILD)/worker: $(SRC) $(HDR) $(TEX_HDR)
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++20 -Wall -Wextra -Wpedantic -Werror $(INCLUDES) $(SRC) $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
captures:
	python3 -B fixtures.py "$(BUILD)/captures"
test-vulkan: test $(BUILD)/worker
	python3 -B integration.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_tex.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_mul.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_add.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_rgb565.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_d1rgb555.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_d8rgb888.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_dp3.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
	python3 -B test_half_constant.py "$(abspath $(BUILD)/worker)" "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG)
test-oracle:
	python3 -B oracle.py "$(RSX_CGC)"

.PHONY: test-frc test-frc-vulkan
$(BUILD)/frc-raw-vulkan: frc_raw_vulkan.cpp
	mkdir -p "$(BUILD)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++20 -Wall -Wextra -Wpedantic -Werror $< $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
test-frc:
	python3 -B test_frc.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-frc-vulkan: $(BUILD)/worker $(BUILD)/frc-raw-vulkan
	python3 -B test_frc.py --vulkan "$(abspath $(BUILD)/worker)" "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-frc
test-vulkan: test-frc-vulkan

.PHONY: test-min test-min-vulkan
# The FRC raw storage-buffer worker is operation-agnostic: it supplies
# no arithmetic or inputs, only dispatch and result-byte readback.
test-min:
	python3 -B test_min.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-min-vulkan: $(BUILD)/worker $(BUILD)/frc-raw-vulkan
	python3 -B test_min.py --vulkan "$(abspath $(BUILD)/worker)" "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-min
test-vulkan: test-min-vulkan

.PHONY: test-max test-max-vulkan
test-max:
	python3 -B test_max.py $(if $(STATIC3_ELF),--elf "$(STATIC3_ELF)")
test-max-vulkan: $(BUILD)/worker $(BUILD)/frc-raw-vulkan
	python3 -B test_max.py --vulkan "$(abspath $(BUILD)/worker)" "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC3_ELF),--elf "$(STATIC3_ELF)")
test: test-max
test-vulkan: test-max-vulkan

.PHONY: test-flr test-flr-vulkan
test-flr:
	python3 -B test_flr.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-flr-vulkan: $(BUILD)/worker $(BUILD)/frc-raw-vulkan
	python3 -B test_flr.py --vulkan "$(abspath $(BUILD)/worker)" "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-flr
test-vulkan: test-flr-vulkan

.PHONY: test-frc-pair test-frc-pair-vulkan
test-frc-pair:
	python3 -B test_frc_pair.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-frc-pair-vulkan: $(BUILD)/worker $(BUILD)/frc-raw-vulkan
	python3 -B test_frc_pair.py --vulkan "$(abspath $(BUILD)/worker)" "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-frc-pair
test-vulkan: test-frc-pair-vulkan

.PHONY: test-mad test-mad-vulkan
test-mad:
	python3 -B test_mad.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-mad-vulkan: $(BUILD)/worker $(BUILD)/frc-raw-vulkan
	python3 -B test_mad.py --vulkan "$(abspath $(BUILD)/worker)" "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-mad
test-vulkan: test-mad-vulkan

.PHONY: test-mad-frc test-mad-frc-vulkan
test-mad-frc:
	python3 -B test_mad_frc.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-mad-frc-vulkan: $(BUILD)/worker $(BUILD)/frc-raw-vulkan
	python3 -B test_mad_frc.py --vulkan "$(abspath $(BUILD)/worker)" "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-mad-frc
test-vulkan: test-mad-frc-vulkan

.PHONY: test-natural-prefix test-natural-prefix-vulkan
test-natural-prefix:
	python3 -B test_natural_prefix.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-natural-prefix-vulkan: $(BUILD)/frc-raw-vulkan
	python3 -B test_natural_prefix.py --vulkan "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-natural-prefix
test-vulkan: test-natural-prefix-vulkan

.PHONY: test-experimental-sin-prefix test-experimental-sin-prefix-vulkan
test-experimental-sin-prefix:
	python3 -B test_experimental_sin_prefix.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-experimental-sin-prefix-vulkan: $(BUILD)/frc-raw-vulkan
	python3 -B test_experimental_sin_prefix.py --vulkan "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-experimental-sin-prefix
test-vulkan: test-experimental-sin-prefix-vulkan

.PHONY: test-agreement-mad-prefix test-agreement-mad-prefix-vulkan
test-agreement-mad-prefix:
	python3 -B test_agreement_mad_prefix.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-agreement-mad-prefix-vulkan: $(BUILD)/frc-raw-vulkan
	python3 -B test_agreement_mad_prefix.py --vulkan "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-agreement-mad-prefix
test-vulkan: test-agreement-mad-prefix-vulkan

.PHONY: test-tainted-mul-prefix
test-tainted-mul-prefix:
	python3 -B test_tainted_mul_prefix.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-tainted-mul-prefix

.PHONY: test-natural-half-mul
test-natural-half-mul:
	python3 -B test_natural_half_mul.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-natural-half-mul

.PHONY: test-natural-tainted-add test-natural-tainted-add-vulkan
test-natural-tainted-add:
	python3 -B test_natural_tainted_add.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-natural-tainted-add-vulkan: $(BUILD)/frc-raw-vulkan
	python3 -B test_natural_tainted_add.py --vulkan "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-natural-tainted-add
test-vulkan: test-natural-tainted-add-vulkan

.PHONY: test-natural-ninth-mad-audit test-natural-ninth-mad-audit-vulkan
test-natural-ninth-mad-audit:
	python3 -B test_natural_ninth_mad_audit.py $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test-natural-ninth-mad-audit-vulkan: $(BUILD)/frc-raw-vulkan
	python3 -B test_natural_ninth_mad_audit.py --vulkan "$(abspath $(BUILD)/frc-raw-vulkan)" "$(GLSLANG)" "$(SPIRV_VAL)" $(if $(STATIC4_ELF),--elf "$(STATIC4_ELF)")
test: test-natural-ninth-mad-audit
test-vulkan: test-natural-ninth-mad-audit-vulkan
