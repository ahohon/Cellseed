CXX ?= c++
CXXFLAGS ?= -O2 -g
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
VULKAN_LIBS ?= -lvulkan
RSX_CGC ?= rsx-cgc
DEVICE_ARG ?=
INCS = -I../raster-seed/include -I../rsxseed/include -I../rsx-draw-seed/include -I../rsx-draw-seed/tests -I../include -I../vulkan-seed/src
SRC = ../textured-triangle-reference/triangle.cpp ../texture-reference/texture.cpp ../rsxseed/src/fifo.cpp ../raster-seed/src/raster.cpp ../rsx-draw-seed/src/draw.cpp ../src/ppu.cpp ../src/memory.cpp ../vulkan-seed/src/renderer.cpp
HEADERS = vp.hpp io.hpp
.PHONY: test test-vulkan test-oracle
.DELETE_ON_ERROR:
$(BUILD):
	mkdir -p "$@"
$(BUILD)/%.cmd: %.hex prepare.py | $(BUILD)
	python3 prepare.py "$<" "$@"
$(BUILD)/vp-test: test.cpp vp.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) test.cpp vp.cpp $(LDFLAGS) -o "$@"
$(BUILD)/vp-emit: emit.cpp vp.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) emit.cpp vp.cpp $(LDFLAGS) -o "$@"
$(BUILD)/%.vert: $(BUILD)/%.cmd $(BUILD)/vp-emit
	"$(BUILD)/vp-emit" "$<" > "$@"
$(BUILD)/%.vert.spv: $(BUILD)/%.vert
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$@"
$(BUILD)/textured.frag.spv: ../textured-triangle-reference/textured.frag | $(BUILD)
	"$(GLSLANG)" -V --target-env vulkan1.0 "$<" -o "$@"
	"$(SPIRV_VAL)" --target-env vulkan1.0 "$@"
$(BUILD)/vk-test: vk_test.cpp vp.cpp $(HEADERS) $(SRC) ../vulkan-seed/src/renderer.hpp ../textured-triangle-reference/fixtures.hpp ../textured-triangle-reference/triangle.hpp ../rsx-draw-seed/tests/guest_capture.hpp ../texture-reference/fixtures.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) vk_test.cpp vp.cpp $(SRC) $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
test: $(BUILD)/vp-test $(BUILD)/identity.cmd $(BUILD)/original.cmd $(BUILD)/identity.vert $(BUILD)/original.vert
	"$(BUILD)/vp-test" "$(BUILD)/identity.cmd" "$(BUILD)/original.cmd"
test-oracle:
	python3 -B oracle.py "$(RSX_CGC)"
test-vulkan: $(BUILD)/vk-test $(BUILD)/identity.vert.spv $(BUILD)/original.vert.spv $(BUILD)/textured.frag.spv $(BUILD)/identity.cmd $(BUILD)/original.cmd
	"$(BUILD)/vk-test" $(DEVICE_ARG) "$(BUILD)/identity.cmd" "$(BUILD)/identity.vert.spv" "$(BUILD)/original.cmd" "$(BUILD)/original.vert.spv" "$(BUILD)/textured.frag.spv"
.PHONY: test-oracle-sweep
test-oracle-sweep: $(BUILD)/vp-emit
	python3 -B oracle.py "$(RSX_CGC)" "$(BUILD)/vp-emit"
MUL_SCENES = product signed self chain
MUL_CMDS = $(addprefix $(BUILD)/,$(addsuffix .cmd,$(MUL_SCENES)))
MUL_SHADERS = $(addprefix $(BUILD)/,$(addsuffix .vert.spv,$(MUL_SCENES)))
.PHONY: test-mul test-mul-vulkan test-mul-oracle
$(BUILD)/product.vert $(BUILD)/signed.vert $(BUILD)/self.vert $(BUILD)/chain.vert: $(BUILD)/%.vert: $(BUILD)/%.cmd $(BUILD)/vp-emit
	"$(BUILD)/vp-emit" --mov-mul "$<" > "$@"
$(BUILD)/mul-test: mul_test.cpp vp.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) mul_test.cpp vp.cpp $(LDFLAGS) -o "$@"
test-mul: $(BUILD)/mul-test $(MUL_CMDS)
	"$(BUILD)/mul-test" $(MUL_CMDS)
test-mul-vulkan: $(BUILD)/vk-test $(MUL_SHADERS) $(BUILD)/textured.frag.spv $(MUL_CMDS)
	"$(BUILD)/vk-test" --mul $(DEVICE_ARG) $(foreach n,$(MUL_SCENES),"$(BUILD)/$(n).cmd" "$(BUILD)/$(n).vert.spv") "$(BUILD)/textured.frag.spv"
test-mul-oracle: $(BUILD)/mul-test $(BUILD)/vp-emit
	python3 -B mul_oracle.py "$(RSX_CGC)" "$(BUILD)/mul-test" "$(BUILD)/vp-emit"
ADD_SCENES = sum difference add_chain offset
ADD_CMDS = $(addprefix $(BUILD)/,$(addsuffix .cmd,$(ADD_SCENES)))
ADD_SHADERS = $(addprefix $(BUILD)/,$(addsuffix .vert.spv,$(ADD_SCENES)))
.PHONY: test-add test-add-oracle test-add-vulkan
$(BUILD)/sum.vert $(BUILD)/difference.vert $(BUILD)/add_chain.vert $(BUILD)/offset.vert: $(BUILD)/%.vert: $(BUILD)/%.cmd $(BUILD)/vp-emit
	"$(BUILD)/vp-emit" --mov-mul-add "$<" > "$@"
$(BUILD)/add-test: add_test.cpp vp.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) add_test.cpp vp.cpp $(LDFLAGS) -o "$@"
test-add: $(BUILD)/add-test $(ADD_CMDS)
	"$(BUILD)/add-test" $(ADD_CMDS)
	python3 -B add_numbers.py "$(BUILD)/add-test" "$(BUILD)/sum.cmd"
test-add-vulkan: $(BUILD)/vk-test $(ADD_SHADERS) $(BUILD)/textured.frag.spv $(ADD_CMDS)
	"$(BUILD)/vk-test" --add $(DEVICE_ARG) $(foreach n,$(ADD_SCENES),"$(BUILD)/$(n).cmd" "$(BUILD)/$(n).vert.spv") "$(BUILD)/textured.frag.spv"
test-add-oracle: $(BUILD)/add-test $(BUILD)/vp-emit
	python3 -B add_oracle.py "$(RSX_CGC)" "$(BUILD)/add-test" "$(BUILD)/vp-emit"
MM_SCENES = minimum maximum bounds bound_pos mixed_bound
MM_CMDS = $(addprefix $(BUILD)/,$(addsuffix .cmd,$(MM_SCENES)))
MM_SHADERS = $(addprefix $(BUILD)/,$(addsuffix .vert.spv,$(MM_SCENES)))
.PHONY: test-minmax test-minmax-oracle test-minmax-vulkan
$(BUILD)/minimum.vert $(BUILD)/maximum.vert $(BUILD)/bounds.vert $(BUILD)/bound_pos.vert $(BUILD)/mixed_bound.vert: $(BUILD)/%.vert: $(BUILD)/%.cmd $(BUILD)/vp-emit
	"$(BUILD)/vp-emit" --minmax "$<" > "$@"
$(BUILD)/mm-test: mm_test.cpp vp.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) mm_test.cpp vp.cpp $(LDFLAGS) -o "$@"
test-minmax: $(BUILD)/mm-test $(MM_CMDS)
	"$(BUILD)/mm-test" $(MM_CMDS)
	python3 -B mm_numbers.py "$(BUILD)/mm-test" "$(BUILD)/minimum.cmd" "$(BUILD)/maximum.cmd"
test-minmax-vulkan: $(BUILD)/vk-test $(MM_SHADERS) $(BUILD)/textured.frag.spv $(MM_CMDS)
	"$(BUILD)/vk-test" --minmax $(DEVICE_ARG) $(foreach n,$(MM_SCENES),"$(BUILD)/$(n).cmd" "$(BUILD)/$(n).vert.spv") "$(BUILD)/textured.frag.spv"
test-minmax-oracle: $(BUILD)/mm-test $(BUILD)/vp-emit
	python3 -B mm_oracle.py "$(RSX_CGC)" "$(BUILD)/mm-test" "$(BUILD)/vp-emit"

.PHONY: test-dp4 test-dp4-vulkan test-dp4-oracle
$(BUILD)/dp4-test: dp4_test.cpp vp.cpp dp4_constants.cpp vp.hpp dp4_constants.hpp io.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) dp4_test.cpp vp.cpp dp4_constants.cpp $(LDFLAGS) -o "$@"
$(BUILD)/dp4-cpu: dp4_worker.cpp vp.cpp dp4_constants.cpp vp.hpp dp4_constants.hpp io.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) -DDP4_CPU_ONLY dp4_worker.cpp vp.cpp dp4_constants.cpp $(LDFLAGS) -o "$@"
$(BUILD)/dp4-worker: dp4_worker.cpp vp.cpp dp4_constants.cpp vp.hpp dp4_constants.hpp io.hpp ../vulkan-seed/src/renderer.cpp ../vulkan-seed/src/renderer.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) dp4_worker.cpp vp.cpp dp4_constants.cpp ../vulkan-seed/src/renderer.cpp $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
test-dp4: $(BUILD)/dp4-test $(BUILD)/matrix.cmd $(BUILD)/dp4-cpu
	"$(BUILD)/dp4-test" "$(BUILD)/matrix.cmd"
	python3 -B dp4_primitives.py "$(abspath $(BUILD)/dp4-cpu)" $(if $(PRIMITIVES_ELF),--elf "$(PRIMITIVES_ELF)")
test-dp4-vulkan: test-dp4 $(BUILD)/dp4-worker
	python3 -B dp4_primitives.py "$(abspath $(BUILD)/dp4-worker)" --vulkan "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG) $(if $(PRIMITIVES_ELF),--elf "$(PRIMITIVES_ELF)")
test-dp4-oracle:
	python3 -B dp4_primitives.py --compiler "$(RSX_CGC)"

.PHONY: test-static-pair test-static-pair-vulkan
$(BUILD)/static-pair-cpu: static_pair_worker.cpp vp.cpp dp4_constants.cpp vp.hpp dp4_constants.hpp io.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) -DDP4_CPU_ONLY static_pair_worker.cpp vp.cpp dp4_constants.cpp $(LDFLAGS) -o "$@"
$(BUILD)/static-pair-worker: static_pair_worker.cpp vp.cpp dp4_constants.cpp vp.hpp dp4_constants.hpp io.hpp ../vulkan-seed/src/renderer.cpp ../vulkan-seed/src/renderer.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(INCS) $(CXXFLAGS) $(COMMON) static_pair_worker.cpp vp.cpp dp4_constants.cpp ../vulkan-seed/src/renderer.cpp $(LDFLAGS) $(VULKAN_LIBS) -o "$@"
test-static-pair: $(BUILD)/static-pair-cpu
	python3 -B static_pair.py "$(abspath $(BUILD)/static-pair-cpu)" $(if $(STATIC1_ELF),--elf "$(STATIC1_ELF)")
test-static-pair-vulkan: $(BUILD)/static-pair-worker
	python3 -B static_pair.py "$(abspath $(BUILD)/static-pair-worker)" --vulkan "$(GLSLANG)" "$(SPIRV_VAL)" $(DEVICE_ARG) $(if $(STATIC1_ELF),--elf "$(STATIC1_ELF)")
