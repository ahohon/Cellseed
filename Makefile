CXX ?= c++
PYTHON ?= python3
BUILD ?= build
CPPFLAGS += -Iinclude
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
CORE = src/ram_output.cpp src/gcm_user_fifo.cpp src/prx_import.cpp src/memory.cpp src/ppu.cpp src/spu.cpp src/elf.cpp src/lv2.cpp src/dma.cpp src/mfc.cpp src/spu_elf.cpp src/scheduler.cpp
OBJ = $(patsubst src/%.cpp,$(BUILD)/%.o,$(CORE))
APP = $(BUILD)/cellseed
TEST = $(BUILD)/cpu_tests
LV2_TEST = $(BUILD)/lv2_tests
DMA_TEST = $(BUILD)/dma_tests
MFC_TEST = $(BUILD)/mfc_tests
SPU_ELF_TEST = $(BUILD)/spu_elf_tests
SCHED_TEST = $(BUILD)/scheduler_tests
PPU_BENCH = $(BUILD)/ppu_bench
MEM_DIFF = $(BUILD)/memory_diff_tests

FRAME = tools/frametrace
FRAME_SMOKE = $(BUILD)/frametrace_smoke

.PHONY: all test test-cpu test-lv2 test-dma test-mfc test-spu-elf test-scheduler test-ppu-perf test-cross-ppu test-frametrace bench bench-cpu-suite clean
all: $(APP)
.PHONY: test-022
test: test-022
test-022: $(BUILD)/ppu_022 $(BUILD)/spu_022
	$(BUILD)/ppu_022
	$(BUILD)/spu_022
	$(MAKE) -C fp-mov-reference test
$(BUILD)/inspect_cpu_output: tools/inspect_cpu_output.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/ppu_022 $(BUILD)/spu_022: $(BUILD)/%: tests/%.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD):
	mkdir -p "$@"
$(BUILD)/%.o: src/%.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(APP): $(OBJ) $(BUILD)/main.o $(BUILD)/demo_scheduler.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/cpu_tests.o: tests/cpu_tests.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(TEST): $(OBJ) $(BUILD)/cpu_tests.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/lv2_tests.o: tests/lv2_tests.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(LV2_TEST): $(OBJ) $(BUILD)/lv2_tests.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/dma_tests.o: tests/dma_tests.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(DMA_TEST): $(OBJ) $(BUILD)/dma_tests.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/mfc_tests.o: tests/mfc_tests.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(MFC_TEST): $(OBJ) $(BUILD)/mfc_tests.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_elf_tests.o: tests/spu_elf_tests.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(SPU_ELF_TEST): $(OBJ) $(BUILD)/spu_elf_tests.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/scheduler_tests.o: tests/scheduler_tests.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(SCHED_TEST): $(OBJ) $(BUILD)/scheduler_tests.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/memory_diff_tests.o: tests/memory_diff_tests.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(MEM_DIFF): $(BUILD)/memory.o $(BUILD)/memory_diff_tests.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/fixture.elf: tools/make_fixture.py | $(BUILD)
	$(PYTHON) $< $@
$(BUILD)/fixture-v1.elf: tools/make_fixture.py | $(BUILD)
	$(PYTHON) $< $@ --elf-v1
test: test-cpu test-lv2 test-dma test-mfc test-spu-elf test-scheduler test-ppu-perf test-frametrace
test-cross-ppu: $(APP)
	$(PYTHON) tools/test_cross_ppu.py --emulator $(APP) --out $(BUILD)/cross-ppu
test-ppu-perf: $(MEM_DIFF) $(PPU_BENCH)
	$(MEM_DIFF)
	$(PPU_BENCH) compute 1000
	$(PPU_BENCH) memory 1000
test-scheduler: $(APP) $(SCHED_TEST)
	$(SCHED_TEST)
	$(APP) --demo-sched 1 > $(BUILD)/sched-1.txt
	$(APP) --demo-sched 3 > $(BUILD)/sched-3.txt
	$(APP) --demo-sched 64 > $(BUILD)/sched-64.txt
	$(APP) --demo-sched 3 > $(BUILD)/sched-repeat.txt
	grep -Fx 'mfc.get.commands=1 mfc.put.commands=2 ppu.r3=50' $(BUILD)/sched-1.txt
	grep -Fx 'mfc.get.commands=1 mfc.put.commands=2 ppu.r3=50' $(BUILD)/sched-3.txt
	grep -Fx 'mfc.get.commands=1 mfc.put.commands=2 ppu.r3=50' $(BUILD)/sched-64.txt
	cmp $(BUILD)/sched-3.txt $(BUILD)/sched-repeat.txt
test-spu-elf: $(APP) $(SPU_ELF_TEST) $(BUILD)/spu_longjmp_ops $(BUILD)/spu_memset_ops $(BUILD)/spu_memset_o2_ops $(BUILD)/spu_memcpy_ops $(BUILD)/spu_strlen_ops $(BUILD)/spu_strcmp_ops $(BUILD)/spu_widen_shift_ops $(BUILD)/spu_shlqbyi_ops $(BUILD)/spu_dfa_driver
	$(SPU_ELF_TEST)
	$(PYTHON) tests/spu_elf_cli.py $(APP) -v
	$(PYTHON) tests/test_spu_preflight_cli.py $(APP) -v
	$(PYTHON) tests/spu_bytes_cli.py $(APP) -v
	$(BUILD)/spu_longjmp_ops
	$(BUILD)/spu_memset_ops
	$(BUILD)/spu_memset_o2_ops
	$(BUILD)/spu_memcpy_ops
	$(BUILD)/spu_strlen_ops
	$(BUILD)/spu_strcmp_ops
	$(BUILD)/spu_widen_shift_ops
	$(BUILD)/spu_shlqbyi_ops
	$(PYTHON) tests/test_spu_dfa.py $(BUILD)/spu_dfa_driver
	$(PYTHON) tools/make_spu_dfa_fixture.py $(BUILD)/spu-dfa.elf
	$(APP) --spu-elf $(BUILD)/spu-dfa.elf > $(BUILD)/spu-dfa.txt
	grep -Fx 'stop=stop-and-signal pc=0x11c opcode=0x00002123 retired=8 signal=8483' $(BUILD)/spu-dfa.txt
	grep -Fx 'spu.r3=0,2048,0,0' $(BUILD)/spu-dfa.txt
	$(PYTHON) tools/make_spu_strip_tag_fixture.py $(BUILD)/spu-strip-tag.elf
	$(APP) --spu-elf $(BUILD)/spu-strip-tag.elf > $(BUILD)/spu-strip-tag.txt
	grep -Fx 'stop=stop-and-signal pc=0x114 opcode=0x00002123 retired=6 signal=8483' $(BUILD)/spu-strip-tag.txt
	grep -Fx 'spu.r3=16716672,610839776,1522768128,0' $(BUILD)/spu-strip-tag.txt
	$(PYTHON) tools/make_spu_scale_pack_fixture.py $(BUILD)/spu-scale-pack.elf
	$(APP) --spu-elf $(BUILD)/spu-scale-pack.elf > $(BUILD)/spu-scale-pack.txt
	grep -Fx 'stop=stop-and-signal pc=0x114 opcode=0x00002123 retired=6 signal=8483' $(BUILD)/spu-scale-pack.txt
	grep -Fx 'spu.r3=591751051,1469832744,0,0' $(BUILD)/spu-scale-pack.txt
	$(PYTHON) tools/make_spu_unsigned_filter_fixture.py $(BUILD)/spu-unsigned-filter.elf
	$(APP) --spu-elf $(BUILD)/spu-unsigned-filter.elf > $(BUILD)/spu-unsigned-filter.txt
	grep -Fx 'stop=stop-and-signal pc=0x128 opcode=0x00002123 retired=11 signal=8483' $(BUILD)/spu-unsigned-filter.txt
	grep -Fx 'spu.r3=1090,0,0,0' $(BUILD)/spu-unsigned-filter.txt
	$(PYTHON) tools/make_spu_prefix_scan_fixture.py $(BUILD)/spu-prefix-scan.elf
	$(APP) --spu-elf $(BUILD)/spu-prefix-scan.elf > $(BUILD)/spu-prefix-scan.txt
	grep -Fx 'stop=stop-and-signal pc=0x128 opcode=0x00002123 retired=11 signal=8483' $(BUILD)/spu-prefix-scan.txt
	grep -Fx 'spu.r3=7,12,12,12' $(BUILD)/spu-prefix-scan.txt
	$(PYTHON) tools/make_spu_overlap_fixture.py $(BUILD)/spu-overlap.elf
	$(APP) --spu-elf $(BUILD)/spu-overlap.elf > $(BUILD)/spu-overlap.txt
	grep -Fx 'stop=stop-and-signal pc=0x124 opcode=0x00002123 retired=10 signal=8483' $(BUILD)/spu-overlap.txt
	grep -Fx 'spu.r3=66051,16909060,84281096,202182159' $(BUILD)/spu-overlap.txt
	$(PYTHON) tools/make_spu_copy_mask_fixture.py $(BUILD)/spu-copy-mask.elf
	$(APP) --spu-elf $(BUILD)/spu-copy-mask.elf > $(BUILD)/spu-copy-mask.txt
	grep -Fx 'stop=stop-and-signal pc=0x118 opcode=0x00002123 retired=7 signal=8483' $(BUILD)/spu-copy-mask.txt
	grep -Fx 'spu.r3=4294967295,4294967295,0,0' $(BUILD)/spu-copy-mask.txt
	$(PYTHON) tools/make_spu_hint_shift_fixture.py $(BUILD)/spu-hint-shift.elf
	$(APP) --spu-elf $(BUILD)/spu-hint-shift.elf > $(BUILD)/spu-hint-shift.txt
	grep -Fx 'stop=stop-and-signal pc=0x120 opcode=0x00002123 retired=9 signal=8483' $(BUILD)/spu-hint-shift.txt
	grep -Fx 'spu.r3=4294967295,0,0,4294967295' $(BUILD)/spu-hint-shift.txt
	$(PYTHON) tools/make_spu_span_fixture.py $(BUILD)/spu-span.elf
	$(APP) --spu-elf $(BUILD)/spu-span.elf > $(BUILD)/spu-span.txt
	grep -Fx 'stop=stop-and-signal pc=0x138 opcode=0x00002123 retired=15 signal=8483' $(BUILD)/spu-span.txt
	grep -Fx 'spu.r3=66051,77964709,2768833035,202182159' $(BUILD)/spu-span.txt
	$(PYTHON) tools/make_spu_longjmp_ops_fixture.py $(BUILD)/spu-rotate-mask.elf
	$(APP) --spu-elf $(BUILD)/spu-rotate-mask.elf > $(BUILD)/spu-rotate-mask.txt
	grep -Fx 'stop=stop-and-signal pc=0x124 opcode=0x00002123 retired=10 signal=8483' $(BUILD)/spu-rotate-mask.txt
	grep -Fx 'spu.r3=4278255360,0,4278190335,0' $(BUILD)/spu-rotate-mask.txt
test-mfc: $(APP) $(MFC_TEST)
	$(MFC_TEST)
	$(APP) --demo-mfc > $(BUILD)/mfc-result.txt
	grep -Fx 'mfc.get.commands=1 mfc.put.commands=1 mfc.tag.status=0x4,0x80000000' $(BUILD)/mfc-result.txt
	grep -Fx 'ppu.r3=50' $(BUILD)/mfc-result.txt
test-dma: $(APP) $(DMA_TEST)
	$(DMA_TEST)
	$(APP) --demo-dma > $(BUILD)/dma-result.txt
	grep -Fx 'dma.get.bytes=16 dma.put.bytes=16' $(BUILD)/dma-result.txt
	grep -Fx 'ppu.r3=50' $(BUILD)/dma-result.txt
test-lv2: $(APP) $(LV2_TEST)
	$(LV2_TEST)
	$(PYTHON) tests/lv2_cli.py $(APP) -v
test-cpu: $(APP) $(TEST) $(BUILD)/fixture.elf $(BUILD)/fixture-v1.elf
	$(TEST)
	$(APP) --demo-ppu
	$(APP) --demo-spu
	$(APP) --elf $(BUILD)/fixture.elf > $(BUILD)/elf-result.txt
	grep -Fx 'ppu.r3=42' $(BUILD)/elf-result.txt
	$(APP) --elf-v1 $(BUILD)/fixture-v1.elf > $(BUILD)/elf-v1-result.txt
	grep -Fx 'ppu.r3=42' $(BUILD)/elf-v1-result.txt
	! $(APP) --elf $(BUILD)/fixture.elf 1 > $(BUILD)/budget.txt
	grep -q '^stop=budget ' $(BUILD)/budget.txt
$(FRAME_SMOKE): $(FRAME)/tests/writer_smoke.cpp $(FRAME)/include/guest_flip_trace.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread $< $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/annotated_frametrace_smoke: $(FRAME)/tests/annotated_writer_smoke.cpp $(FRAME)/include/guest_flip_trace.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread $< $(LDFLAGS) $(LDLIBS) -o $@
test-frametrace: $(FRAME_SMOKE) $(BUILD)/annotated_frametrace_smoke
	$(PYTHON) -m unittest discover -s $(FRAME)/tests -v
	$(FRAME_SMOKE) > $(BUILD)/frametrace-smoke.csv
	$(PYTHON) $(FRAME)/frametrace.py guest $(BUILD)/frametrace-smoke.csv
	$(BUILD)/annotated_frametrace_smoke > $(BUILD)/annotated-frametrace-smoke.csv
	$(PYTHON) $(FRAME)/frametrace.py guest-window $(BUILD)/annotated-frametrace-smoke.csv --sample-ms 1
$(BUILD)/ppu_bench.o: tools/ppu_bench.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(PPU_BENCH): $(BUILD)/memory.o $(BUILD)/ppu.o $(BUILD)/ppu_bench.o
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
bench-cpu-suite: $(PPU_BENCH)
	$(PPU_BENCH) compute 25000000
	$(PPU_BENCH) memory 7000000
bench: $(APP)
	$(APP) --cpu-bench
clean:
	$(RM) -r -- $(BUILD)

-include $(OBJ:.o=.d) $(BUILD)/main.d $(BUILD)/cpu_tests.d $(BUILD)/lv2_tests.d $(BUILD)/dma_tests.d $(BUILD)/mfc_tests.d $(BUILD)/spu_elf_tests.d $(BUILD)/scheduler_tests.d $(BUILD)/demo_scheduler.d $(BUILD)/ppu_bench.d $(BUILD)/memory_diff_tests.d $(BUILD)/spu_printf_event.d


# Compare budgeted execution with the public single-instruction entry point.
.PHONY: test-ppu-dispatch
test: test-ppu-dispatch
test-ppu-dispatch: $(BUILD)/ppu_dispatch_tests
	$(BUILD)/ppu_dispatch_tests
$(BUILD)/ppu_dispatch_tests: tests/ppu_dispatch_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-ppu-stack test-ppu-stack-isa
test: test-ppu-stack-isa
test-ppu-stack-isa: $(BUILD)/ppu_stack_tests
	$(BUILD)/ppu_stack_tests
$(BUILD)/ppu_stack_tests: tests/ppu_stack_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-ppu-stack: $(APP)
	$(PYTHON) tools/test_ppu_stack.py --emulator $(APP) --out $(BUILD)/ppu-stack

# Portable ISA vectors are required; real cross-GCC and QEMU are optional.
.PHONY: test-ppu-integer test-ppu-compiler
test: test-ppu-integer
test-ppu-integer: $(BUILD)/ppu_integer_tests
	$(BUILD)/ppu_integer_tests
$(BUILD)/ppu_integer_tests: tests/ppu_integer_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-ppu-compiler: $(APP)
	$(PYTHON) tools/test_ppu_compiler.py --emulator $(APP) --out $(BUILD)/ppu-compiler


.PHONY: test-imports test-reference-workload
test: test-imports
test-imports:
	$(PYTHON) tests/test_psl1ght_imports.py -v

# Standalone reference markers are not emulated flip or monitor presentations.
test-reference-workload:
	$(MAKE) -C reference-workload test

.PHONY: test-prx-runtime
test: test-prx-runtime
$(BUILD)/prx_runtime_tests: tests/prx_runtime_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-runtime: $(APP) $(BUILD)/prx_runtime_tests
	$(PYTHON) tools/make_runtime_import_fixture.py $(BUILD)/prx-runtime.elf
	$(BUILD)/prx_runtime_tests $(BUILD)/prx-runtime.elf
	$(PYTHON) tests/test_prx_runtime.py $(APP) -v

.PHONY: test-prx-libc
test: test-prx-libc
$(BUILD)/prx_libc_tests: tests/prx_libc_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-libc: $(APP) $(BUILD)/prx_libc_tests
	$(PYTHON) tools/make_libc_import_fixture.py $(BUILD)/prx-libc.elf
	$(BUILD)/prx_libc_tests $(BUILD)/prx-libc.elf
	$(PYTHON) tests/test_prx_libc.py $(APP) -v

.PHONY: test-cell-thread
test: test-cell-thread
$(BUILD)/cell_thread_tests: tests/cell_thread_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-cell-thread: $(APP) $(BUILD)/cell_thread_tests
	$(PYTHON) tools/make_cell_thread_fixture.py $(BUILD)/cell-thread.elf
	$(PYTHON) tools/make_cell_thread_fixture.py --prx-v4 $(BUILD)/cell-thread-v4.elf
	$(BUILD)/cell_thread_tests $(BUILD)/cell-thread.elf $(BUILD)/cell-thread-v4.elf
	$(PYTHON) tests/cell_thread_cli.py $(APP) -v
.PHONY: test-prx-v4
test: test-prx-v4
test-prx-v4: $(APP)
	$(PYTHON) tests/prx_v4_cli.py $(APP) -v

.PHONY: test-tty
test: test-tty
$(BUILD)/lv2_tty_tests: tests/lv2_tty_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-tty: $(APP) $(BUILD)/lv2_tty_tests
	$(BUILD)/lv2_tty_tests
	$(PYTHON) tests/test_tty_cli.py $(APP) -v

.PHONY: test-main-stack
test: test-main-stack
$(BUILD)/main_stack_tests: tests/main_stack_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-main-stack: $(APP) $(BUILD)/main_stack_tests
	$(BUILD)/main_stack_tests
	$(PYTHON) tests/main_stack_cli.py $(APP) -v


.PHONY: test-prx-lwmutex
test: test-prx-lwmutex
$(BUILD)/prx_lwmutex_tests: tests/prx_lwmutex_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-lwmutex: $(APP) $(BUILD)/prx_lwmutex_tests
	$(PYTHON) tools/make_lwmutex_fixture.py $(BUILD)/prx-lwmutex.elf
	$(BUILD)/prx_lwmutex_tests $(BUILD)/prx-lwmutex.elf
	$(PYTHON) tests/test_prx_lwmutex.py $(APP) -v

.PHONY: test-lv2-meminfo
test: test-lv2-meminfo
$(BUILD)/lv2_meminfo_tests: tests/lv2_meminfo_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-meminfo: $(APP) $(BUILD)/lv2_meminfo_tests
	$(BUILD)/lv2_meminfo_tests
	$(PYTHON) tests/test_meminfo_cli.py $(APP) -v


# Optional local GNU SPU + pinned plaintext Newlib source proof. No downloads.
.PHONY: test-spu-newlib
test-spu-newlib: $(APP) $(BUILD)/spu_newlib_state $(BUILD)/spu_longjmp_state
	$(PYTHON) tools/test_spu_newlib.py --source "$(SPU_NEWLIB_SOURCE)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_newlib_state" --longjmp-check "$(BUILD)/spu_longjmp_state"
$(BUILD)/spu_newlib_state: $(OBJ) tests/spu_newlib_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_newlib_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-prx-lock
test: test-prx-lock
$(BUILD)/prx_lock_tests: tests/prx_lock_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-lock: $(APP) $(BUILD)/prx_lock_tests
	$(PYTHON) tools/make_lock_fixture.py $(BUILD)/prx-lock.elf
	$(BUILD)/prx_lock_tests $(BUILD)/prx-lock.elf
	$(PYTHON) tests/test_prx_lock.py $(APP) -v

.PHONY: test-public-trace
test: test-public-trace
test-public-trace:
	$(PYTHON) tests/test_public_trace.py -v


$(BUILD)/spu_longjmp_ops: $(OBJ) tests/spu_longjmp_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_longjmp_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_longjmp_state: $(OBJ) tests/spu_longjmp_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_longjmp_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-prx-exithooks
test: test-prx-exithooks
$(BUILD)/prx_exithook_tests: tests/prx_exithook_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-exithooks: $(APP) $(BUILD)/prx_exithook_tests
	$(PYTHON) tools/make_exithook_fixture.py $(BUILD)/prx-exithooks.elf
	$(BUILD)/prx_exithook_tests $(BUILD)/prx-exithooks.elf
	$(PYTHON) tests/test_prx_exithooks.py $(APP) -v

# Optional evidence from the original public ELF, supplied locally; never download.
.PHONY: test-public-puts-argument
test-public-puts-argument: $(BUILD)/public-puts-argument
	@test -n "$(BASIC_ELF)" || { echo "set BASIC_ELF to the pinned public basic.ppu.elf"; exit 2; }
	@$(PYTHON) -c 'from pathlib import Path; import hashlib,sys; p=Path(sys.argv[1]); sys.exit(0 if p.stat().st_size==89100 and hashlib.sha256(p.read_bytes()).hexdigest()=="0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d" else "unexpected public ELF")' "$(BASIC_ELF)"
	$(BUILD)/public-puts-argument "$(BASIC_ELF)"
$(BUILD)/public-puts-argument: tests/optional/basic_puts_argument.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@


# Offline, opt-in. The external compiler and original routine are not bundled.
.PHONY: test-spu-memset
test-spu-memset: $(APP) $(BUILD)/spu_memset_state
	$(PYTHON) tools/test_spu_memset.py --source "$(SPU_MEMSET_SOURCE)" --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_memset_state"
$(BUILD)/spu_memset_ops: $(OBJ) tests/spu_memset_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_memset_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_memset_state: $(OBJ) tests/spu_memset_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_memset_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-prx-thread-id
test: test-prx-thread-id
$(BUILD)/prx_thread_id_tests: tests/prx_thread_id_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-thread-id: $(APP) $(BUILD)/prx_thread_id_tests
	$(PYTHON) tools/make_thread_id_fixture.py $(BUILD)/prx-thread-id.elf
	$(BUILD)/prx_thread_id_tests $(BUILD)/prx-thread-id.elf
	$(PYTHON) tests/test_prx_thread_id.py $(APP) -v

$(BUILD)/spu_memset_o2_ops: $(OBJ) tests/spu_memset_o2_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_memset_o2_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-prx-destroy
test: test-prx-destroy
$(BUILD)/prx_destroy_tests: tests/prx_destroy_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-destroy: $(APP) $(BUILD)/prx_destroy_tests
	$(PYTHON) tools/make_destroy_fixture.py $(BUILD)/prx-destroy.elf
	$(BUILD)/prx_destroy_tests $(BUILD)/prx-destroy.elf
	$(PYTHON) tests/test_prx_destroy.py $(APP) -v

.PHONY: test-public-observer-unit
test: test-public-observer-unit
test-public-observer-unit:
	$(PYTHON) tests/test_public_observer.py -v

$(BUILD)/inspect-public-basic: tools/inspect_public_basic.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-memcpy
test-spu-memcpy: $(APP) $(BUILD)/spu_memcpy_state
	$(PYTHON) tools/test_spu_memcpy.py --source "$(SPU_MEMCPY_SOURCE)" --header "$(SPU_VEC_HEADER)" --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_memcpy_state"
$(BUILD)/spu_memcpy_ops: $(OBJ) tests/spu_memcpy_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_memcpy_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_memcpy_state: $(OBJ) tests/spu_memcpy_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_memcpy_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-memmove
test-spu-memmove: $(APP) $(BUILD)/spu_memcpy_state
	$(PYTHON) tools/test_spu_memcpy.py --memmove --source "$(SPU_MEMMOVE_SOURCE)" --header "$(SPU_VEC_HEADER)" --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_memcpy_state"

.PHONY: test-spu-strlen
test-spu-strlen: $(APP) $(BUILD)/spu_strlen_state
	$(PYTHON) tools/test_spu_memset.py --strlen --source "$(SPU_STRLEN_SOURCE)" --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_strlen_state"
$(BUILD)/spu_strlen_ops: $(OBJ) tests/spu_strlen_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_strlen_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_strlen_state: $(OBJ) tests/spu_strlen_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_strlen_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-historical-stdout-oracle
test: test-historical-stdout-oracle
test-historical-stdout-oracle:
	$(PYTHON) tests/test_historical_basic_oracle.py -v


.PHONY: test-prx-process-exit
test: test-prx-process-exit
$(BUILD)/prx_process_exit_tests: tests/prx_process_exit_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-process-exit: $(APP) $(BUILD)/prx_process_exit_tests
	$(PYTHON) tools/make_process_exit_fixture.py $(BUILD)/prx-process-exit.elf
	$(BUILD)/prx_process_exit_tests $(BUILD)/prx-process-exit.elf
	$(PYTHON) tests/test_prx_process_exit.py $(APP) -v

.PHONY: test-public-entry-page
$(BUILD)/public-page-heap: tests/optional/public_page_heap.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-public-entry-page: $(APP) $(BUILD)/public-page-heap
	@$(PYTHON) tools/check_public_page.py $(APP) $(BUILD)/public-page-heap "$(BASIC_ELF)" "$(PRIMITIVES_ELF)"
$(BUILD)/basic-write-routes: tests/optional/basic_write_routes.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-strcmp
test-spu-strcmp: $(APP) $(BUILD)/spu_strcmp_state
	$(PYTHON) tools/test_spu_memcpy.py --strcmp --source "$(SPU_STRCMP_SOURCE)" --header "$(SPU_VEC_HEADER)" --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_strcmp_state"
$(BUILD)/spu_strcmp_ops: $(OBJ) tests/spu_strcmp_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_strcmp_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_strcmp_state: $(OBJ) tests/spu_strcmp_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_strcmp_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-prx-video-query
test: test-prx-video-query
$(BUILD)/prx_video_query_tests: tests/prx_video_query_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-video-query: $(APP) $(BUILD)/prx_video_query_tests
	$(PYTHON) tools/make_video_query_fixture.py $(BUILD)/prx-video.elf
	$(BUILD)/prx_video_query_tests $(BUILD)/prx-video.elf
	$(PYTHON) tests/test_prx_video_query.py $(APP) -v

$(BUILD)/primitives-video-route: tests/optional/primitives_video_route.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-u32-widen
test-spu-u32-widen: $(APP) $(BUILD)/spu_u32_widen_state
	$(PYTHON) tools/test_spu_u32_widen.py --source "$(SPU_U32_WIDEN_SOURCE)" --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_u32_widen_state"
$(BUILD)/spu_widen_shift_ops: $(OBJ) tests/spu_widen_shift_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_widen_shift_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_u32_widen_state: $(OBJ) tests/spu_u32_widen_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_u32_widen_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-u64-prefix
test-spu-u64-prefix: $(APP) $(BUILD)/spu_u64_prefix_state
	$(PYTHON) tools/test_spu_u64_prefix.py --source "$(SPU_U64_WIDEN_SOURCE)" --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_u64_prefix_state"
$(BUILD)/spu_shlqbyi_ops: $(OBJ) tests/spu_shlqbyi_ops.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_shlqbyi_ops.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_u64_prefix_state: $(OBJ) tests/spu_u64_prefix_state.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_u64_prefix_state.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-gcm-user-fifo
test: test-gcm-user-fifo
$(BUILD)/gcm_user_fifo_tests: tests/gcm_user_fifo_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-user-fifo: $(APP) $(BUILD)/gcm_user_fifo_tests
	$(BUILD)/gcm_user_fifo_tests
	$(PYTHON) tests/test_gcm_user_fifo.py $(APP) -v


.PHONY: test-ram-output
test: test-ram-output
$(BUILD)/ram_output_tests: tests/ram_output_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-ram-output: $(APP) $(BUILD)/ram_output_tests
	$(BUILD)/ram_output_tests
	$(PYTHON) tests/test_ram_output.py $(APP) -v

.PHONY: test-public-cpu-open-unit
test: test-public-cpu-open-unit
test-public-cpu-open-unit:
	$(PYTHON) tests/test_public_cpu_open.py -v
$(BUILD)/integer-shift-ram-open: tests/optional/integer_shift_ram_open.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-u64-widen
test-spu-u64-widen: test-spu-u64-prefix
$(BUILD)/spu_dfa_driver: $(OBJ) tests/spu_dfa_driver.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/spu_dfa_driver.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-rsx-resources
$(BUILD)/rsx_resources_tests: tests/rsx_resources_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-rsx-resources: $(APP) $(BUILD)/rsx_resources_tests
	$(BUILD)/rsx_resources_tests
	$(PYTHON) tools/make_rsx_resources_fixture.py $(BUILD)/rsx-resources.elf
	$(APP) --lv2-rsx-resources $(BUILD)/rsx-resources.elf > $(BUILD)/rsx-resources.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/rsx-resources.txt
	! $(APP) --lv2 $(BUILD)/rsx-resources.elf > $(BUILD)/rsx-resources-disabled.txt
	grep -Fx 'lv2.unhandled_id=675' $(BUILD)/rsx-resources-disabled.txt
	$(PYTHON) tools/make_rsx_resources_fixture.py $(BUILD)/rsx-oob.elf --mode oob
	! $(APP) --lv2-rsx-resources $(BUILD)/rsx-oob.elf > $(BUILD)/rsx-oob.txt
	grep -q '^stop=memory-fault ' $(BUILD)/rsx-oob.txt
	$(PYTHON) tools/make_rsx_resources_fixture.py $(BUILD)/rsx-stale.elf --mode stale
	! $(APP) --lv2-rsx-resources $(BUILD)/rsx-stale.elf > $(BUILD)/rsx-stale.txt
	grep -q '^stop=memory-fault ' $(BUILD)/rsx-stale.txt
	$(PYTHON) tools/make_rsx_resources_fixture.py $(BUILD)/rsx-double-free.elf --mode double-free
	! $(APP) --lv2-rsx-resources $(BUILD)/rsx-double-free.elf > $(BUILD)/rsx-double-free.txt
	grep -q '^stop=model-limit ' $(BUILD)/rsx-double-free.txt

# 0.23 SPU integer multiply tests; optional compiler-built ELF uses local cross tools.
.PHONY: test-spu-multiply test-spu-multiply-compiled
test: test-spu-multiply
$(BUILD)/spu_mul_ops: tests/spu_mul_ops.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_mul_state: tests/spu_mul_state.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-spu-multiply: $(BUILD)/spu_mul_ops
	$(BUILD)/spu_mul_ops
test-spu-multiply-compiled: $(APP) $(BUILD)/spu_mul_state
	$(PYTHON) tools/test_spu_mul.py --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_mul_state" --out "$(BUILD)/spu-mul-compiled"
test: test-rsx-resources

.PHONY: test-rsx-idle-context
$(BUILD)/rsx_idle_context_tests: tests/rsx_idle_context_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-rsx-idle-context: $(APP) $(BUILD)/rsx_idle_context_tests
	$(BUILD)/rsx_idle_context_tests
	$(PYTHON) tools/make_rsx_idle_context_fixture.py $(BUILD)/rsx-idle-context.elf
	$(APP) --lv2-rsx-idle-context $(BUILD)/rsx-idle-context.elf > $(BUILD)/rsx-idle-context.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/rsx-idle-context.txt
	! $(APP) --lv2-rsx-resources $(BUILD)/rsx-idle-context.elf > $(BUILD)/rsx-idle-disabled.txt
	grep -Fx 'lv2.unhandled_id=670' $(BUILD)/rsx-idle-disabled.txt
	$(PYTHON) tools/make_rsx_idle_context_fixture.py $(BUILD)/rsx-idle-publish.elf --mode publish
	! $(APP) --lv2-rsx-idle-context $(BUILD)/rsx-idle-publish.elf > $(BUILD)/rsx-idle-publish.txt
	grep -q '^stop=model-limit ' $(BUILD)/rsx-idle-publish.txt
	$(PYTHON) tools/make_rsx_idle_context_fixture.py $(BUILD)/rsx-idle-early-free.elf --mode early-free
	! $(APP) --lv2-rsx-idle-context $(BUILD)/rsx-idle-early-free.elf > $(BUILD)/rsx-idle-early-free.txt
	grep -q '^stop=model-limit ' $(BUILD)/rsx-idle-early-free.txt
	$(PYTHON) tools/make_rsx_idle_context_fixture.py $(BUILD)/rsx-idle-wait.elf --mode wait
	! $(APP) --lv2-rsx-idle-context $(BUILD)/rsx-idle-wait.elf > $(BUILD)/rsx-idle-wait.txt
	grep -q '^stop=model-limit ' $(BUILD)/rsx-idle-wait.txt
	$(PYTHON) tools/make_rsx_idle_context_fixture.py $(BUILD)/rsx-idle-stale.elf --mode stale
	! $(APP) --lv2-rsx-idle-context $(BUILD)/rsx-idle-stale.elf > $(BUILD)/rsx-idle-stale.txt
	grep -q '^stop=memory-fault ' $(BUILD)/rsx-idle-stale.txt
test: test-rsx-idle-context

# 0.24 SPU extended-range floating comparison and multiply.
.PHONY: test-spu-single test-spu-single-compiled
test: test-spu-single
$(BUILD)/spu_single_ops: tests/spu_single_ops.cpp tests/spu_single_oracle.hpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_single_state: tests/spu_single_state.cpp tests/spu_single_oracle.hpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-spu-single: $(BUILD)/spu_single_ops
	$(BUILD)/spu_single_ops
test-spu-single-compiled: $(APP) $(BUILD)/spu_single_state
	$(PYTHON) tools/test_spu_single.py --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_single_state" --out "$(BUILD)/spu-single-compiled"

.PHONY: test-ppu-fp-vmx
test: test-ppu-fp-vmx
test-ppu-fp-vmx: $(BUILD)/ppu_fp_vmx_tests
	$(BUILD)/ppu_fp_vmx_tests
$(BUILD)/ppu_fp_vmx_tests: tests/ppu_fp_vmx_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-rsx-mapped-fifo
$(BUILD)/rsx_mapped_fifo_tests: tests/rsx_mapped_fifo_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-rsx-mapped-fifo: $(APP) $(BUILD)/rsx_mapped_fifo_tests
	$(BUILD)/rsx_mapped_fifo_tests
	$(PYTHON) tools/make_rsx_mapped_fifo_fixture.py $(BUILD)/rsx-mapped-fifo.elf
	$(APP) --lv2-rsx-mapped-fifo $(BUILD)/rsx-mapped-fifo.elf > $(BUILD)/rsx-mapped-fifo.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/rsx-mapped-fifo.txt
	grep -Fx 'rsx.mapped_fifo maps=2 unmaps=1 resets=1 publishes=2 nops=1 set_ref_packets=2' $(BUILD)/rsx-mapped-fifo.txt
	! $(APP) --lv2-rsx-idle-context $(BUILD)/rsx-mapped-fifo.elf > $(BUILD)/rsx-mapped-disabled.txt
	grep -Fx 'lv2.unhandled_id=672' $(BUILD)/rsx-mapped-disabled.txt
	@set -e; for mode in hole alias bad-batch pinned unmapped; do \
		$(PYTHON) tools/make_rsx_mapped_fifo_fixture.py $(BUILD)/rsx-mapped-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-rsx-mapped-fifo $(BUILD)/rsx-mapped-$$mode.elf > $(BUILD)/rsx-mapped-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/rsx-mapped-$$mode.txt; \
	done

# 0.25 SPU exact extended-range add/sub and fused operations.
.PHONY: test-spu-fused test-spu-fused-compiled
test: test-spu-fused
$(BUILD)/spu_fused_ops: tests/spu_fused_ops.cpp tests/spu_fused_oracle.hpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_fused_state: tests/spu_fused_state.cpp tests/spu_fused_oracle.hpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-spu-fused: $(BUILD)/spu_fused_ops
	$(BUILD)/spu_fused_ops
test-spu-fused-compiled: $(APP) $(BUILD)/spu_fused_state
	$(PYTHON) tools/test_spu_fused.py --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_fused_state" --out "$(BUILD)/spu-fused-compiled"

.PHONY: test-ppu-vmx-025
test: test-ppu-vmx-025
test-ppu-vmx-025: $(BUILD)/ppu_vmx_025_tests
	$(BUILD)/ppu_vmx_025_tests
$(BUILD)/ppu_vmx_025_tests: tests/ppu_vmx_025_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@

test: test-rsx-mapped-fifo

.PHONY: test-gcm-first-segment
$(BUILD)/gcm_first_segment_observer: tests/optional/gcm_first_segment_observer.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-first-segment: $(APP) $(BUILD)/gcm_first_segment_observer
	$(PYTHON) tools/make_gcm_first_segment_fixture.py $(BUILD)/gcm-first.elf
	$(APP) --lv2-cell-page-gcm-first-segment $(BUILD)/gcm-first.elf > $(BUILD)/gcm-first.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/gcm-first.txt
	grep -Fx 'rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=1 nops=0 set_ref_packets=1' $(BUILD)/gcm-first.txt
	$(BUILD)/gcm_first_segment_observer $(BUILD)/gcm-first.elf --fixture
	! $(APP) --lv2-cell-page $(BUILD)/gcm-first.elf > $(BUILD)/gcm-first-disabled.txt
	grep -Fx 'prx.unhandled=cellGcmSys:0x15bae46b' $(BUILD)/gcm-first-disabled.txt
	@set -e; for mode in preinit wrong-pages bad-size io-output old-sdk repeat callback bad-packet over-current over-segment; do \
		$(PYTHON) tools/make_gcm_first_segment_fixture.py $(BUILD)/gcm-first-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-first-segment $(BUILD)/gcm-first-$$mode.elf > $(BUILD)/gcm-first-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/gcm-first-$$mode.txt; \
	done
	grep -Fx 'gcm.callback=unsupported-segment-rollover' $(BUILD)/gcm-first-callback.txt
	$(BUILD)/gcm_first_segment_observer $(BUILD)/gcm-first-wrong-pages.elf --fixture-invalid
	@set -e; for mode in bad-output bad-config; do \
		$(PYTHON) tools/make_gcm_first_segment_fixture.py $(BUILD)/gcm-first-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-first-segment $(BUILD)/gcm-first-$$mode.elf > $(BUILD)/gcm-first-$$mode.txt; \
		grep -q '^stop=memory-fault ' $(BUILD)/gcm-first-$$mode.txt; \
	done
	$(PYTHON) tools/make_gcm_first_segment_fixture.py $(BUILD)/gcm-first-flip.elf --mode flip
	! $(APP) --lv2-cell-page-gcm-first-segment $(BUILD)/gcm-first-flip.elf > $(BUILD)/gcm-first-flip.txt
	grep -Fx 'prx.unhandled=cellGcmSys:0x21397818' $(BUILD)/gcm-first-flip.txt

# External fixture is never bundled; pinned bytes and exact natural transitions
# are validated by the reader. Usage: make test-public-gcm-first-segment PRIMITIVES_ELF=/path/to/primitives.ppu.elf
.PHONY: test-public-gcm-first-segment
test-public-gcm-first-segment: $(APP) $(BUILD)/gcm_first_segment_observer
	$(PYTHON) tests/optional/primitives_gcm_first_segment.py $(APP) $(BUILD)/gcm_first_segment_observer "$(PRIMITIVES_ELF)"
test: test-gcm-first-segment

.PHONY: test-rsx-dp4
test: test-rsx-dp4
test-rsx-dp4:
	$(MAKE) -C vp-mov-reference test-dp4

.PHONY: test-virtual-video
$(BUILD)/primitives_virtual_video_trace: tests/optional/primitives_virtual_video_trace.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-virtual-video: $(APP) $(BUILD)/virtual_video_tests
	$(PYTHON) tools/make_virtual_video_fixture.py $(BUILD)/virtual-video.elf
	$(APP) --lv2-cell-page-gcm-virtual-video $(BUILD)/virtual-video.elf > $(BUILD)/virtual-video.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/virtual-video.txt
	grep -Fx 'video.virtual=1 resolution_id=1 scan=1 aspect=1 refresh_mask=1 pitch=7680 state_queries=2 configurations=1 config_queries=1 host_display=0 frame=0' $(BUILD)/virtual-video.txt
	! $(APP) --lv2-cell-page-gcm-first-segment $(BUILD)/virtual-video.elf > $(BUILD)/virtual-video-disabled.txt
	grep -Fx 'prx.unhandled=cellSysutil:0x887572d5' $(BUILD)/virtual-video-disabled.txt
	$(BUILD)/virtual_video_tests $(BUILD)/virtual-video.elf
$(BUILD)/virtual_video_tests: tests/virtual_video_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-public-virtual-video
test-public-virtual-video: $(APP) $(BUILD)/primitives_virtual_video_trace
	$(PYTHON) tests/optional/primitives_virtual_video.py $(APP) $(BUILD)/primitives_virtual_video_trace "$(PRIMITIVES_ELF)" $(VIRTUAL_VIDEO_PUBLIC_MODE)

.PHONY: test-display-setup
test-display-setup: $(APP)
	$(PYTHON) tools/make_display_setup_fixture.py $(BUILD)/display-setup.elf
	$(APP) --lv2-cell-page-gcm-display-setup $(BUILD)/display-setup.elf > $(BUILD)/display-setup.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/display-setup.txt
	grep -Fx 'display.setup requested_flip_mode=1 mode_requests=2 buffer_updates=2 flip_completed=0 irq=0 frame=0' $(BUILD)/display-setup.txt
	grep -Fx 'display.buffer id=0 offset=0x0 pitch=5120 width=1280 height=720' $(BUILD)/display-setup.txt
	grep -Fx 'display.buffer id=7 offset=0xf8ff000 pitch=256 width=64 height=16' $(BUILD)/display-setup.txt
	! $(APP) --lv2-cell-page-gcm-virtual-video $(BUILD)/display-setup.elf > $(BUILD)/display-disabled.txt
	grep -Fx 'prx.unhandled=cellGcmSys:0x4ae8d215' $(BUILD)/display-disabled.txt
	$(PYTHON) tools/make_display_setup_fixture.py $(BUILD)/display-bad-id.elf --mode bad-id
	$(APP) --lv2-cell-page-gcm-display-setup $(BUILD)/display-bad-id.elf > $(BUILD)/display-bad-id.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/display-bad-id.txt
	grep -Fx 'display.setup requested_flip_mode=1 mode_requests=2 buffer_updates=2 flip_completed=0 irq=0 frame=0' $(BUILD)/display-bad-id.txt
	@set -e; for mode in zero-width zero-height small-pitch unaligned-pitch unaligned-offset oob overflow bad-dims; do \
		$(PYTHON) tools/make_display_setup_fixture.py $(BUILD)/display-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-display-setup $(BUILD)/display-$$mode.elf > $(BUILD)/display-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/display-$$mode.txt; \
		grep -Fx 'display.setup requested_flip_mode=1 mode_requests=2 buffer_updates=2 flip_completed=0 irq=0 frame=0' $(BUILD)/display-$$mode.txt; \
		grep -Fx 'display.buffer id=0 offset=0x0 pitch=5120 width=1280 height=720' $(BUILD)/display-$$mode.txt; \
	done
	@set -e; for mode in preinit invalid-mode; do \
		$(PYTHON) tools/make_display_setup_fixture.py $(BUILD)/display-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-display-setup $(BUILD)/display-$$mode.elf > $(BUILD)/display-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/display-$$mode.txt; \
	done
	$(PYTHON) tools/make_display_setup_fixture.py $(BUILD)/display-flip.elf --mode flip
	! $(APP) --lv2-cell-page-gcm-display-setup $(BUILD)/display-flip.elf > $(BUILD)/display-flip.txt
	grep -Fx 'prx.unhandled=cellGcmSys:0x21397818' $(BUILD)/display-flip.txt

# Run this on the merged 0.25 PPU core; the standalone GCM chain stops at LFS.
.PHONY: test-public-display-setup
test-public-display-setup: $(APP)
	$(PYTHON) tests/optional/primitives_display_setup.py $(APP) "$(PRIMITIVES_ELF)"

.PHONY: test-sysutil-registry
test-sysutil-registry: $(APP)
	$(PYTHON) tools/make_sysutil_registry_fixture.py $(BUILD)/sysutil-registry.elf
	$(APP) --lv2-cell-page-gcm-sysutil-registry $(BUILD)/sysutil-registry.elf > $(BUILD)/sysutil-registry.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/sysutil-registry.txt
	grep -Fx 'sysutil.registry registrations=3 unregistrations=2 callback_dispatch=0 event_source=0' $(BUILD)/sysutil-registry.txt
	grep -Fx 'sysutil.callback slot=0 descriptor=0x23030 userdata=0x9999' $(BUILD)/sysutil-registry.txt
	! grep -q '^sysutil.callback slot=3' $(BUILD)/sysutil-registry.txt
	! $(APP) --lv2-cell-page-gcm-display-setup $(BUILD)/sysutil-registry.elf > $(BUILD)/sysutil-disabled.txt
	grep -Fx 'prx.unhandled=cellSysutil:0x9d98afa0' $(BUILD)/sysutil-disabled.txt
	$(PYTHON) tools/make_sysutil_registry_fixture.py $(BUILD)/sysutil-invalid-slot.elf --mode invalid-slot
	$(APP) --lv2-cell-page-gcm-sysutil-registry $(BUILD)/sysutil-invalid-slot.elf > $(BUILD)/sysutil-invalid-slot.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/sysutil-invalid-slot.txt
	@set -e; for mode in null bad-entry bad-toc bad-pointer unaligned check; do \
		$(PYTHON) tools/make_sysutil_registry_fixture.py $(BUILD)/sysutil-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-sysutil-registry $(BUILD)/sysutil-$$mode.elf > $(BUILD)/sysutil-$$mode.txt; \
		grep -Fx 'sysutil.registry registrations=3 unregistrations=2 callback_dispatch=0 event_source=0' $(BUILD)/sysutil-$$mode.txt; \
		grep -Fx 'sysutil.callback slot=0 descriptor=0x23030 userdata=0x9999' $(BUILD)/sysutil-$$mode.txt; \
	done
	@set -e; for mode in null bad-entry bad-toc; do grep -q '^stop=model-limit ' $(BUILD)/sysutil-$$mode.txt; done
	@set -e; for mode in bad-pointer unaligned; do grep -q '^stop=memory-fault ' $(BUILD)/sysutil-$$mode.txt; done
	grep -Fx 'prx.unhandled=cellSysutil:0x189a74da' $(BUILD)/sysutil-check.txt

# Optional diagnostic proof requires the separately tested newer FPU delta.
.PHONY: test-public-sysutil-registry
test-public-sysutil-registry: $(APP)
	$(PYTHON) tests/optional/primitives_sysutil_registry.py $(APP) "$(PRIMITIVES_ELF)"

.PHONY: test-ppu-fpu-027
test: test-ppu-fpu-027
test-ppu-fpu-027: $(BUILD)/ppu_fpu_027_tests
	$(BUILD)/ppu_fpu_027_tests
$(BUILD)/ppu_fpu_027_tests: tests/ppu_fpu_027_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@

# 0.27 SPU scaled integer/extended-single conversion.
.PHONY: test-spu-convert test-spu-convert-compiled
test: test-spu-convert
$(BUILD)/spu_convert_ops: tests/spu_convert_ops.cpp tests/spu_convert_oracle.hpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_convert_state: tests/spu_convert_state.cpp tests/spu_convert_oracle.hpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-spu-convert: $(BUILD)/spu_convert_ops
	$(BUILD)/spu_convert_ops
test-spu-convert-compiled: $(APP) $(BUILD)/spu_convert_state
	$(PYTHON) tools/test_spu_convert.py --compiler "$(SPU_CC)" --assembler "$(SPU_AS)" --linker "$(SPU_LD)" --emulator "$(APP)" --state-check "$(BUILD)/spu_convert_state" --out "$(BUILD)/spu-convert-compiled"

test: test-virtual-video test-display-setup test-sysutil-registry

.PHONY: test-large-tty
test: test-large-tty
$(BUILD)/lv2_large_tty_tests: tests/lv2_large_tty_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-large-tty: $(APP) $(BUILD)/lv2_large_tty_tests
	$(BUILD)/lv2_large_tty_tests
	$(PYTHON) tests/test_large_tty_cli.py $(APP) -v

$(BUILD)/inspect_vpu_large_tty: tools/inspect_vpu_large_tty.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-vpu-large-tty
test-public-vpu-large-tty: $(APP) $(BUILD)/inspect_vpu_large_tty
	$(PYTHON) tools/verify_public_vpu_large_tty.py $(APP) "$(VPU_ELF)" "$(VPU_EXPECTED)"


.PHONY: test-sysutil-pending
$(BUILD)/sysutil_pending_tests: tests/sysutil_pending_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-sysutil-pending: $(APP) $(BUILD)/sysutil_pending_tests
	$(PYTHON) tools/make_sysutil_poll_fixture.py $(BUILD)/sysutil-poll.elf
	$(APP) --lv2-cell-page-gcm-sysutil-poll $(BUILD)/sysutil-poll.elf > $(BUILD)/sysutil-poll.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/sysutil-poll.txt
	grep -Fx 'sysutil.pending count=0 empty_polls=2 blocked_polls=0 dispatch=0 event_source=0' $(BUILD)/sysutil-poll.txt
	! $(APP) --lv2-cell-page-gcm-sysutil-registry $(BUILD)/sysutil-poll.elf > $(BUILD)/sysutil-poll-disabled.txt
	grep -Fx 'prx.unhandled=cellSysutil:0x189a74da' $(BUILD)/sysutil-poll-disabled.txt
	$(BUILD)/sysutil_pending_tests $(BUILD)/sysutil-poll.elf

# Optional public proof requires the separately tested newer FPU PPU core.
.PHONY: test-public-unpublished-fifo
$(BUILD)/primitives_unpublished_fifo: tests/optional/primitives_unpublished_fifo.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-unpublished-fifo: $(APP) $(BUILD)/primitives_unpublished_fifo
	$(PYTHON) tests/optional/primitives_unpublished_fifo.py $(APP) $(BUILD)/primitives_unpublished_fifo "$(PRIMITIVES_ELF)"


.PHONY: test-flip-waiting
test-flip-waiting: $(APP)
	$(PYTHON) tools/make_flip_waiting_fixture.py $(BUILD)/flip-waiting.elf
	$(APP) --lv2-cell-page-gcm-flip-waiting $(BUILD)/flip-waiting.elf > $(BUILD)/flip-waiting.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/flip-waiting.txt
	grep -Fx 'gcm.flip_status=waiting resets=2 waiting_queries=2 submitted=0 completed=0 irq=0 frame=0' $(BUILD)/flip-waiting.txt
	! $(APP) --lv2-cell-page-gcm-sysutil-poll $(BUILD)/flip-waiting.elf > $(BUILD)/flip-waiting-disabled.txt
	grep -Fx 'prx.unhandled=cellGcmSys:0xb2e761d4' $(BUILD)/flip-waiting-disabled.txt
	@set -e; for mode in preinit unknown; do \
		$(PYTHON) tools/make_flip_waiting_fixture.py $(BUILD)/flip-waiting-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-flip-waiting $(BUILD)/flip-waiting-$$mode.elf > $(BUILD)/flip-waiting-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/flip-waiting-$$mode.txt; \
		grep -Fx 'gcm.flip_status=unknown resets=0 waiting_queries=0 submitted=0 completed=0 irq=0 frame=0' $(BUILD)/flip-waiting-$$mode.txt; \
	done
	$(PYTHON) tools/make_flip_waiting_fixture.py $(BUILD)/flip-waiting-flip.elf --mode flip
	! $(APP) --lv2-cell-page-gcm-flip-waiting $(BUILD)/flip-waiting-flip.elf > $(BUILD)/flip-waiting-flip.txt
	grep -Fx 'prx.unhandled=cellGcmSys:0x21397818' $(BUILD)/flip-waiting-flip.txt

.PHONY: test-public-flip-waiting
test-public-flip-waiting: $(APP)
	$(PYTHON) tests/optional/primitives_flip_waiting.py $(APP) "$(PRIMITIVES_ELF)"


.PHONY: test-flip-append
test-flip-append: $(APP)
	$(PYTHON) tools/make_flip_append_fixture.py $(BUILD)/flip-append.elf
	$(APP) --lv2-cell-page-gcm-flip-append $(BUILD)/flip-append.elf > $(BUILD)/flip-append.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/flip-append.txt
	grep -Fx 'gcm.flip_append commands=1 last_ea=0x30001000 last_id=0 completed=0 irq=0 frame=0' $(BUILD)/flip-append.txt
	! $(APP) --lv2-cell-page-gcm-flip-waiting $(BUILD)/flip-append.elf > $(BUILD)/flip-append-disabled.txt
	grep -Fx 'prx.unhandled=cellGcmSys:0x21397818' $(BUILD)/flip-append-disabled.txt
	@set -e; for mode in preinit no-reset no-buffer wrong-context invalid-id near-end; do \
		$(PYTHON) tools/make_flip_append_fixture.py $(BUILD)/flip-append-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-flip-append $(BUILD)/flip-append-$$mode.elf > $(BUILD)/flip-append-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/flip-append-$$mode.txt; \
		grep -Fx 'gcm.flip_append commands=0 last_ea=0x0 last_id=0 completed=0 irq=0 frame=0' $(BUILD)/flip-append-$$mode.txt; \
	done
	$(PYTHON) tools/make_flip_append_fixture.py $(BUILD)/flip-append-publish.elf --mode publish
	! $(APP) --lv2-cell-page-gcm-flip-append $(BUILD)/flip-append-publish.elf > $(BUILD)/flip-append-publish.txt
	grep -q '^stop=model-limit ' $(BUILD)/flip-append-publish.txt
	grep -Fx 'gcm.fifo_pointers guest_put=0x1008 consumer_get=0x1000' $(BUILD)/flip-append-publish.txt
	$(BUILD)/flip_append_tests $(BUILD)/flip-append.elf $(BUILD)/flip-append-no-reset.elf $(BUILD)/flip-append-no-buffer.elf $(BUILD)/flip-append-wrong-context.elf $(BUILD)/flip-append-invalid-id.elf $(BUILD)/flip-append-near-end.elf

.PHONY: test-public-published-fifo
$(BUILD)/primitives_published_fifo: tests/optional/primitives_published_fifo.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-published-fifo: $(APP) $(BUILD)/primitives_published_fifo
	$(PYTHON) tests/optional/primitives_published_fifo.py $(APP) $(BUILD)/primitives_published_fifo "$(PRIMITIVES_ELF)"
$(BUILD)/flip_append_tests: tests/flip_append_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-flip-append: $(BUILD)/flip_append_tests


.PHONY: test-ppu-sqrt-030
test: test-ppu-sqrt-030
test-ppu-sqrt-030: $(BUILD)/ppu_sqrt_030_tests
	$(BUILD)/ppu_sqrt_030_tests
$(BUILD)/ppu_sqrt_030_tests: tests/ppu_sqrt_030_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-ppu-vmx-madd-031
test: test-ppu-vmx-madd-031
test-ppu-vmx-madd-031: $(BUILD)/ppu_vmx_madd_031_tests
	$(BUILD)/ppu_vmx_madd_031_tests
$(BUILD)/ppu_vmx_madd_031_tests: tests/ppu_vmx_madd_031_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@

# Integrated 0.32 GCM and RSX regression gates.
test: test-sysutil-pending test-flip-waiting test-flip-append test-rsx-matrix-draw
.PHONY: test-rsx-matrix-draw
test-rsx-matrix-draw:
	$(MAKE) -C rsx-matrix-draw-reference test


.PHONY: test-raster-state
test-raster-state: $(APP)
	$(PYTHON) tools/make_raster_state_fixture.py $(BUILD)/raster-state.elf
	$(APP) --lv2-cell-page-gcm-raster-state $(BUILD)/raster-state.elf > $(BUILD)/raster-state.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/raster-state.txt
	grep -Fx 'rsx.raster_state packets=8 writes=17 renderer=0 frame=0' $(BUILD)/raster-state.txt
	grep -Fx 'rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=1 nops=1 set_ref_packets=1' $(BUILD)/raster-state.txt
	! $(APP) --lv2-cell-page-gcm-flip-append $(BUILD)/raster-state.elf > $(BUILD)/raster-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/raster-disabled.txt
	@set -e; for mode in draw flip bad-mask bad-mrt bad-viewport nan bad-depth nonincrement truncated mixed-range; do \
		$(PYTHON) tools/make_raster_state_fixture.py $(BUILD)/raster-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-raster-state $(BUILD)/raster-$$mode.elf > $(BUILD)/raster-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/raster-$$mode.txt; \
		grep -Fx 'rsx.raster_state packets=8 writes=17 renderer=0 frame=0' $(BUILD)/raster-$$mode.txt; \
		grep -Fx 'rsx.raster_state color_mask=0x1010101' $(BUILD)/raster-$$mode.txt; \
		grep -Fx 'rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=1 nops=1 set_ref_packets=1' $(BUILD)/raster-$$mode.txt; \
	done
	$(BUILD)/raster_state_tests $(BUILD)/raster-state.elf $(BUILD)/raster-draw.elf $(BUILD)/raster-flip.elf $(BUILD)/raster-bad-mask.elf $(BUILD)/raster-bad-mrt.elf $(BUILD)/raster-bad-viewport.elf $(BUILD)/raster-nan.elf $(BUILD)/raster-bad-depth.elf $(BUILD)/raster-nonincrement.elf $(BUILD)/raster-truncated.elf $(BUILD)/raster-mixed-range.elf
$(BUILD)/raster_state_tests: tests/raster_state_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-raster-state: $(BUILD)/raster_state_tests

.PHONY: test-public-raster-state
test-public-raster-state: $(APP)
	$(PYTHON) tests/optional/primitives_raster_state.py $(APP) "$(PRIMITIVES_ELF)"


.PHONY: test-ppu-vmx-fp-032
test: test-ppu-vmx-fp-032
test-ppu-vmx-fp-032: $(BUILD)/ppu_vmx_fp_032_tests
	$(BUILD)/ppu_vmx_fp_032_tests
$(BUILD)/ppu_vmx_fp_032_tests: tests/ppu_vmx_fp_032_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@

test: test-raster-state


.PHONY: test-transform-state
test-transform-state: $(APP)
	$(PYTHON) tools/make_transform_state_fixture.py $(BUILD)/transform-state.elf
	$(APP) --lv2-cell-page-gcm-transform-state $(BUILD)/transform-state.elf > $(BUILD)/transform-state.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/transform-state.txt
	grep -Fx 'rsx.transform_state packets=8 writes=25 uploaded_instructions=5 execution=0 frame=0' $(BUILD)/transform-state.txt
	grep -Fx 'rsx.transform_load=7' $(BUILD)/transform-state.txt
	grep -Fx 'rsx.transform_start=6' $(BUILD)/transform-state.txt
	! $(APP) --lv2-cell-page-gcm-raster-state $(BUILD)/transform-state.elf > $(BUILD)/transform-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/transform-disabled.txt
	@set -e; for mode in draw flip bad-load bad-start overflow partial over-method-range nonincrement truncated mixed-range; do \
		$(PYTHON) tools/make_transform_state_fixture.py $(BUILD)/transform-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-transform-state $(BUILD)/transform-$$mode.elf > $(BUILD)/transform-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/transform-$$mode.txt; \
		grep -Fx 'rsx.transform_state packets=8 writes=25 uploaded_instructions=5 execution=0 frame=0' $(BUILD)/transform-$$mode.txt; \
		grep -Fx 'rsx.transform_load=7' $(BUILD)/transform-$$mode.txt; \
		grep -Fx 'rsx.transform_start=6' $(BUILD)/transform-$$mode.txt; \
	done
	$(PYTHON) tools/make_transform_state_fixture.py $(BUILD)/transform-missing-load.elf --mode missing-load
	! $(APP) --lv2-cell-page-gcm-transform-state $(BUILD)/transform-missing-load.elf > $(BUILD)/transform-missing-load.txt
	grep -q '^stop=model-limit ' $(BUILD)/transform-missing-load.txt
	grep -Fx 'rsx.transform_state packets=0 writes=0 uploaded_instructions=0 execution=0 frame=0' $(BUILD)/transform-missing-load.txt
	$(BUILD)/transform_state_tests $(BUILD)/transform-state.elf $(BUILD)/transform-draw.elf $(BUILD)/transform-flip.elf $(BUILD)/transform-bad-load.elf $(BUILD)/transform-bad-start.elf $(BUILD)/transform-overflow.elf $(BUILD)/transform-partial.elf $(BUILD)/transform-over-method-range.elf $(BUILD)/transform-nonincrement.elf $(BUILD)/transform-truncated.elf $(BUILD)/transform-mixed-range.elf $(BUILD)/transform-missing-load.elf
$(BUILD)/transform_state_tests: tests/transform_state_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-transform-state: $(BUILD)/transform_state_tests

.PHONY: test-public-transform-state
test-public-transform-state: $(APP)
	$(PYTHON) tests/optional/primitives_transform_state.py $(APP) "$(PRIMITIVES_ELF)"

test: test-transform-state

.PHONY: test-ppu-vmx-est-033
test: test-ppu-vmx-est-033
test-ppu-vmx-est-033: $(BUILD)/ppu_vmx_est_033_tests
	$(BUILD)/ppu_vmx_est_033_tests
$(BUILD)/ppu_vmx_est_033_tests: tests/ppu_vmx_est_033_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-shader-parameters
test-shader-parameters: $(APP)
	$(PYTHON) tools/make_shader_parameters_fixture.py $(BUILD)/shader-parameters.elf
	$(APP) --lv2-cell-page-gcm-shader-parameters $(BUILD)/shader-parameters.elf > $(BUILD)/shader-parameters.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/shader-parameters.txt
	grep -Fx 'rsx.shader_parameters packets=7 writes=21 uploaded_constants=4 execution=0 frame=0' $(BUILD)/shader-parameters.txt
	grep -Fx 'rsx.input_mask=0x9' $(BUILD)/shader-parameters.txt
	grep -Fx 'rsx.output_mask=0x25' $(BUILD)/shader-parameters.txt
	grep -Fx 'rsx.requested_timeout=0x20ffff' $(BUILD)/shader-parameters.txt
	grep -Fx 'rsx.constant_load=467' $(BUILD)/shader-parameters.txt
	! $(APP) --lv2-cell-page-gcm-transform-state $(BUILD)/shader-parameters.elf > $(BUILD)/shader-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/shader-disabled.txt
	@set -e; for mode in draw flip bad-input bad-output bad-timeout bad-load overflow partial over-method-range nonincrement truncated; do \
		$(PYTHON) tools/make_shader_parameters_fixture.py $(BUILD)/shader-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-shader-parameters $(BUILD)/shader-$$mode.elf > $(BUILD)/shader-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/shader-$$mode.txt; \
		grep -Fx 'rsx.shader_parameters packets=7 writes=21 uploaded_constants=4 execution=0 frame=0' $(BUILD)/shader-$$mode.txt; \
		grep -Fx 'rsx.input_mask=0x9' $(BUILD)/shader-$$mode.txt; \
		grep -Fx 'rsx.constant_load=467' $(BUILD)/shader-$$mode.txt; \
	done
	$(PYTHON) tools/make_shader_parameters_fixture.py $(BUILD)/shader-missing-load.elf --mode missing-load
	! $(APP) --lv2-cell-page-gcm-shader-parameters $(BUILD)/shader-missing-load.elf > $(BUILD)/shader-missing-load.txt
	grep -q '^stop=model-limit ' $(BUILD)/shader-missing-load.txt
	grep -Fx 'rsx.shader_parameters packets=0 writes=0 uploaded_constants=0 execution=0 frame=0' $(BUILD)/shader-missing-load.txt
	$(BUILD)/shader_parameters_tests $(BUILD)/shader-parameters.elf $(BUILD)/shader-draw.elf $(BUILD)/shader-flip.elf $(BUILD)/shader-bad-input.elf $(BUILD)/shader-bad-output.elf $(BUILD)/shader-bad-timeout.elf $(BUILD)/shader-bad-load.elf $(BUILD)/shader-overflow.elf $(BUILD)/shader-partial.elf $(BUILD)/shader-over-method-range.elf $(BUILD)/shader-nonincrement.elf $(BUILD)/shader-truncated.elf $(BUILD)/shader-missing-load.elf
$(BUILD)/shader_parameters_tests: tests/shader_parameters_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-shader-parameters: $(BUILD)/shader_parameters_tests

.PHONY: test-public-shader-parameters
test-public-shader-parameters: $(APP)
	$(PYTHON) tests/optional/primitives_shader_parameters.py $(APP) "$(PRIMITIVES_ELF)"

# Integrated shader parameter regression.
test: test-shader-parameters

.PHONY: test-vertex-arrays
test-vertex-arrays: $(APP)
	$(PYTHON) tools/make_vertex_arrays_fixture.py $(BUILD)/vertex-arrays.elf
	$(APP) --lv2-cell-page-gcm-vertex-arrays $(BUILD)/vertex-arrays.elf > $(BUILD)/vertex-arrays.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/vertex-arrays.txt
	grep -Fx 'rsx.vertex_arrays packets=6 writes=7 fetch=0 frame=0' $(BUILD)/vertex-arrays.txt
	grep -Fx 'rsx.vertex_array index=15 format=0x412 element=4 stride=4 capacity=1 offset=0xf8ffffc' $(BUILD)/vertex-arrays.txt
	! $(APP) --lv2-cell-page-gcm-shader-parameters $(BUILD)/vertex-arrays.elf > $(BUILD)/vertex-arrays-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/vertex-arrays-disabled.txt
	@set -e; for mode in draw flip bad-type bad-count bad-stride bad-alignment bad-frequency bad-index-span main-memory offset-oob rebind-oob nonincrement truncated; do \
		$(PYTHON) tools/make_vertex_arrays_fixture.py $(BUILD)/vertex-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-vertex-arrays $(BUILD)/vertex-$$mode.elf > $(BUILD)/vertex-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/vertex-$$mode.txt; \
		grep -Fx 'rsx.vertex_arrays packets=6 writes=7 fetch=0 frame=0' $(BUILD)/vertex-$$mode.txt; \
		grep -Fx 'rsx.vertex_array index=15 format=0x412 element=4 stride=4 capacity=1 offset=0xf8ffffc' $(BUILD)/vertex-$$mode.txt; \
	done
	$(PYTHON) tools/make_vertex_arrays_fixture.py $(BUILD)/vertex-missing-format.elf --mode missing-format
	! $(APP) --lv2-cell-page-gcm-vertex-arrays $(BUILD)/vertex-missing-format.elf > $(BUILD)/vertex-missing-format.txt
	grep -q '^stop=model-limit ' $(BUILD)/vertex-missing-format.txt
	grep -Fx 'rsx.vertex_arrays packets=0 writes=0 fetch=0 frame=0' $(BUILD)/vertex-missing-format.txt
	$(BUILD)/vertex_arrays_tests $(BUILD)/vertex-arrays.elf $(BUILD)/vertex-draw.elf $(BUILD)/vertex-flip.elf $(BUILD)/vertex-bad-type.elf $(BUILD)/vertex-bad-count.elf $(BUILD)/vertex-bad-stride.elf $(BUILD)/vertex-bad-alignment.elf $(BUILD)/vertex-bad-frequency.elf $(BUILD)/vertex-bad-index-span.elf $(BUILD)/vertex-main-memory.elf $(BUILD)/vertex-offset-oob.elf $(BUILD)/vertex-rebind-oob.elf $(BUILD)/vertex-nonincrement.elf $(BUILD)/vertex-truncated.elf $(BUILD)/vertex-missing-format.elf
$(BUILD)/vertex_arrays_tests: tests/vertex_arrays_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-vertex-arrays: $(BUILD)/vertex_arrays_tests

.PHONY: test-public-vertex-arrays
test-public-vertex-arrays: $(APP)
	$(PYTHON) tests/optional/primitives_vertex_arrays.py $(APP) "$(PRIMITIVES_ELF)"


.PHONY: test-ppu-vmx-format-036
test: test-ppu-vmx-format-036
test-ppu-vmx-format-036: $(BUILD)/ppu_vmx_format_036_tests
	$(BUILD)/ppu_vmx_format_036_tests
$(BUILD)/ppu_vmx_format_036_tests: tests/ppu_vmx_format_036_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-event-flags
test: test-event-flags
$(BUILD)/lv2_event_flags_tests: tests/lv2_event_flags_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-event-flags: $(APP) $(BUILD)/lv2_event_flags_tests
	$(BUILD)/lv2_event_flags_tests
	$(PYTHON) tests/test_event_flags_cli.py $(APP) -v

$(BUILD)/inspect_public_event_flags: tools/inspect_public_event_flags.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-event-flags
test-public-event-flags: $(APP) $(BUILD)/inspect_public_event_flags
	$(PYTHON) tools/verify_public_event_flags.py $(APP) "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"

test: test-vertex-arrays

.PHONY: test-ppu-vmx-fused-038
test: test-ppu-vmx-fused-038
test-ppu-vmx-fused-038: $(BUILD)/ppu_vmx_fused_038_tests
	$(BUILD)/ppu_vmx_fused_038_tests
$(BUILD)/ppu_vmx_fused_038_tests: tests/ppu_vmx_fused_038_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-fragment-binding
test-fragment-binding: $(APP)
	$(PYTHON) tools/make_fragment_binding_fixture.py $(BUILD)/fragment-binding.elf
	$(APP) --lv2-cell-page-gcm-fragment-binding $(BUILD)/fragment-binding.elf > $(BUILD)/fragment-binding.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/fragment-binding.txt
	grep -Fx 'rsx.fragment_binding packets=4 writes=4 execution=0 frame=0' $(BUILD)/fragment-binding.txt
	grep -Fx 'rsx.fragment_address=0xf8fff01' $(BUILD)/fragment-binding.txt
	grep -Fx 'rsx.fragment_local_offset=0xf8fff00' $(BUILD)/fragment-binding.txt
	grep -Fx 'rsx.fragment_control=0x2000440' $(BUILD)/fragment-binding.txt
	! $(APP) --lv2-cell-page-gcm-vertex-arrays $(BUILD)/fragment-binding.elf > $(BUILD)/fragment-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/fragment-disabled.txt
	@set -e; for mode in draw flip bad-location main-memory bad-align bad-high offset-oob bad-control mixed-count nonincrement truncated; do \
		$(PYTHON) tools/make_fragment_binding_fixture.py $(BUILD)/fragment-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-fragment-binding $(BUILD)/fragment-$$mode.elf > $(BUILD)/fragment-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/fragment-$$mode.txt; \
		grep -Fx 'rsx.fragment_binding packets=4 writes=4 execution=0 frame=0' $(BUILD)/fragment-$$mode.txt; \
		grep -Fx 'rsx.fragment_address=0xf8fff01' $(BUILD)/fragment-$$mode.txt; \
		grep -Fx 'rsx.fragment_control=0x2000440' $(BUILD)/fragment-$$mode.txt; \
	done
	$(PYTHON) tools/make_fragment_binding_fixture.py $(BUILD)/fragment-missing-address.elf --mode missing-address
	! $(APP) --lv2-cell-page-gcm-fragment-binding $(BUILD)/fragment-missing-address.elf > $(BUILD)/fragment-missing-address.txt
	grep -q '^stop=model-limit ' $(BUILD)/fragment-missing-address.txt
	grep -Fx 'rsx.fragment_binding packets=0 writes=0 execution=0 frame=0' $(BUILD)/fragment-missing-address.txt
	$(BUILD)/fragment_binding_tests $(BUILD)/fragment-binding.elf $(BUILD)/fragment-draw.elf $(BUILD)/fragment-flip.elf $(BUILD)/fragment-bad-location.elf $(BUILD)/fragment-main-memory.elf $(BUILD)/fragment-bad-align.elf $(BUILD)/fragment-bad-high.elf $(BUILD)/fragment-offset-oob.elf $(BUILD)/fragment-bad-control.elf $(BUILD)/fragment-mixed-count.elf $(BUILD)/fragment-nonincrement.elf $(BUILD)/fragment-truncated.elf $(BUILD)/fragment-missing-address.elf
$(BUILD)/fragment_binding_tests: tests/fragment_binding_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-fragment-binding: $(BUILD)/fragment_binding_tests

.PHONY: test-public-fragment-binding
test-public-fragment-binding: $(APP)
	$(PYTHON) tests/optional/primitives_fragment_binding.py $(APP) "$(PRIMITIVES_ELF)"


.PHONY: test-surface-state
test-surface-state: $(APP)
	$(PYTHON) tools/make_surface_state_fixture.py $(BUILD)/surface-state.elf
	$(APP) --lv2-cell-page-gcm-surface-state $(BUILD)/surface-state.elf > $(BUILD)/surface-state.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/surface-state.txt
	grep -Fx 'rsx.surface_state packets=11 writes=21 complete=1 width=64 height=32 color_span=8192 depth_span=8192 render=0 frame=0' $(BUILD)/surface-state.txt
	grep -Fx 'rsx.surface_binding index=0 dma=0xfeed0000 offset=0x0 pitch=256' $(BUILD)/surface-state.txt
	grep -Fx 'rsx.surface_binding index=4 dma=0xfeed0000 offset=0x2000 pitch=256' $(BUILD)/surface-state.txt
	! $(APP) --lv2-cell-page-gcm-fragment-binding $(BUILD)/surface-state.elf > $(BUILD)/surface-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/surface-disabled.txt
	@set -e; for mode in clear draw flip bad-dma bad-format bad-target pitch-small pitch-align offset-oob offset-align overlap bad-log bad-clip bad-origin inactive-pitch bad-window bad-shader-window; do \
		$(PYTHON) tools/make_surface_state_fixture.py $(BUILD)/surface-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-surface-state $(BUILD)/surface-$$mode.elf > $(BUILD)/surface-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/surface-$$mode.txt; \
		grep -Fx 'rsx.surface_state packets=11 writes=21 complete=1 width=64 height=32 color_span=8192 depth_span=8192 render=0 frame=0' $(BUILD)/surface-$$mode.txt; \
		grep -Fx 'rsx.surface_binding index=0 dma=0xfeed0000 offset=0x0 pitch=256' $(BUILD)/surface-$$mode.txt; \
	done
	$(PYTHON) tools/make_surface_state_fixture.py $(BUILD)/surface-missing-descriptor.elf --mode missing-descriptor
	! $(APP) --lv2-cell-page-gcm-surface-state $(BUILD)/surface-missing-descriptor.elf > $(BUILD)/surface-missing-descriptor.txt
	grep -q '^stop=model-limit ' $(BUILD)/surface-missing-descriptor.txt
	grep -Fx 'rsx.surface_state packets=0 writes=0 complete=0 width=0 height=0 color_span=0 depth_span=0 render=0 frame=0' $(BUILD)/surface-missing-descriptor.txt
	$(PYTHON) tools/make_surface_state_fixture.py $(BUILD)/surface-dma-only.elf --mode dma-only
	$(APP) --lv2-cell-page-gcm-surface-state $(BUILD)/surface-dma-only.elf > $(BUILD)/surface-dma-only.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/surface-dma-only.txt
	grep -Fx 'rsx.surface_state packets=1 writes=1 complete=0 width=0 height=0 color_span=0 depth_span=0 render=0 frame=0' $(BUILD)/surface-dma-only.txt
	$(BUILD)/surface_state_tests $(BUILD)/surface-state.elf $(BUILD)/surface-clear.elf $(BUILD)/surface-draw.elf $(BUILD)/surface-flip.elf $(BUILD)/surface-bad-dma.elf $(BUILD)/surface-bad-format.elf $(BUILD)/surface-bad-target.elf $(BUILD)/surface-pitch-small.elf $(BUILD)/surface-pitch-align.elf $(BUILD)/surface-offset-oob.elf $(BUILD)/surface-offset-align.elf $(BUILD)/surface-overlap.elf $(BUILD)/surface-bad-log.elf $(BUILD)/surface-bad-clip.elf $(BUILD)/surface-bad-origin.elf $(BUILD)/surface-inactive-pitch.elf $(BUILD)/surface-bad-window.elf $(BUILD)/surface-bad-shader-window.elf $(BUILD)/surface-missing-descriptor.elf $(BUILD)/surface-dma-only.elf
$(BUILD)/surface_state_tests: tests/surface_state_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-surface-state: $(BUILD)/surface_state_tests

.PHONY: test-public-surface-state
test-public-surface-state: $(APP)
	$(PYTHON) tests/optional/primitives_surface_state.py $(APP) "$(PRIMITIVES_ELF)"


.PHONY: test-clear-state
test-clear-state: $(APP)
	$(PYTHON) tools/make_clear_state_fixture.py $(BUILD)/clear-state.elf
	$(APP) --lv2-cell-page-gcm-clear-state $(BUILD)/clear-state.elf > $(BUILD)/clear-state.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/clear-state.txt
	grep -Fx 'rsx.clear_state packets=6 writes=7 clears=3 color_pixels=20 depth_pixels=24 draw=0 frame=0' $(BUILD)/clear-state.txt
	! $(APP) --lv2-cell-page-gcm-surface-state $(BUILD)/clear-state.elf > $(BUILD)/clear-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/clear-disabled.txt
	@set -e; for mode in draw flip bad-mask partial-color-write depth-mask-zero bad-scissor plan-limit nonincrement truncated; do \
		$(PYTHON) tools/make_clear_state_fixture.py $(BUILD)/clear-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-clear-state $(BUILD)/clear-$$mode.elf > $(BUILD)/clear-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/clear-$$mode.txt; \
		grep -Fx 'rsx.clear_state packets=6 writes=7 clears=3 color_pixels=20 depth_pixels=24 draw=0 frame=0' $(BUILD)/clear-$$mode.txt; \
	done
	@set -e; for mode in rollback-first no-color no-surface; do \
		$(PYTHON) tools/make_clear_state_fixture.py $(BUILD)/clear-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-clear-state $(BUILD)/clear-$$mode.elf > $(BUILD)/clear-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/clear-$$mode.txt; \
		grep -Fx 'rsx.clear_state packets=0 writes=0 clears=0 color_pixels=0 depth_pixels=0 draw=0 frame=0' $(BUILD)/clear-$$mode.txt; \
	done
	$(BUILD)/clear_state_tests $(BUILD)/clear-state.elf $(BUILD)/clear-draw.elf $(BUILD)/clear-flip.elf $(BUILD)/clear-bad-mask.elf $(BUILD)/clear-partial-color-write.elf $(BUILD)/clear-depth-mask-zero.elf $(BUILD)/clear-bad-scissor.elf $(BUILD)/clear-plan-limit.elf $(BUILD)/clear-nonincrement.elf $(BUILD)/clear-truncated.elf $(BUILD)/clear-rollback-first.elf $(BUILD)/clear-no-color.elf $(BUILD)/clear-no-surface.elf
$(BUILD)/clear_state_tests: tests/clear_state_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-clear-state: $(BUILD)/clear_state_tests

.PHONY: test-public-clear-rollback
$(BUILD)/primitives_clear_rollback: tests/optional/primitives_clear_rollback.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-clear-rollback: $(APP) $(BUILD)/primitives_clear_rollback
	$(PYTHON) tests/optional/primitives_clear_rollback.py $(APP) $(BUILD)/primitives_clear_rollback "$(PRIMITIVES_ELF)"


.PHONY: test-event-immediate
test: test-event-immediate
$(BUILD)/lv2_event_immediate_tests: tests/lv2_event_immediate_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@
test-event-immediate: $(APP) $(BUILD)/lv2_event_immediate_tests
	$(BUILD)/lv2_event_immediate_tests
	$(PYTHON) tests/test_event_immediate_cli.py $(APP) -v
$(BUILD)/inspect_public_event_immediate: tools/inspect_public_event_immediate.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@

test: test-fragment-binding test-surface-state test-clear-state


.PHONY: test-primitive-state
test-primitive-state: $(APP)
	$(PYTHON) tools/make_primitive_state_fixture.py $(BUILD)/primitive-state.elf
	$(APP) --lv2-cell-page-gcm-primitive-state $(BUILD)/primitive-state.elf > $(BUILD)/primitive-state.txt
	grep -Fx 'lv2.exit_status=0' $(BUILD)/primitive-state.txt
	grep -Fx 'rsx.primitive_state packets=12 writes=45 invalidations=4 draw=0 frame=0' $(BUILD)/primitive-state.txt
	grep -Fx 'rsx.primitive_state point_size=0x40a00000' $(BUILD)/primitive-state.txt
	grep -Fx 'rsx.polygon_stipple_words=32' $(BUILD)/primitive-state.txt
	! $(APP) --lv2-cell-page-gcm-clear-state $(BUILD)/primitive-state.elf > $(BUILD)/primitive-disabled.txt
	grep -q '^stop=model-limit ' $(BUILD)/primitive-disabled.txt
	@set -e; for mode in begin draw flip bad-point bad-width bad-bool bad-factor bad-mode short-pattern bad-invalidate bad-invalidate-count nonincrement truncated; do \
		$(PYTHON) tools/make_primitive_state_fixture.py $(BUILD)/primitive-$$mode.elf --mode $$mode; \
		! $(APP) --lv2-cell-page-gcm-primitive-state $(BUILD)/primitive-$$mode.elf > $(BUILD)/primitive-$$mode.txt; \
		grep -q '^stop=model-limit ' $(BUILD)/primitive-$$mode.txt; \
		grep -Fx 'rsx.primitive_state packets=12 writes=45 invalidations=4 draw=0 frame=0' $(BUILD)/primitive-$$mode.txt; \
		grep -Fx 'rsx.primitive_state point_size=0x40a00000' $(BUILD)/primitive-$$mode.txt; \
	done
	$(BUILD)/primitive_state_tests $(BUILD)/primitive-state.elf $(BUILD)/primitive-begin.elf $(BUILD)/primitive-draw.elf $(BUILD)/primitive-flip.elf $(BUILD)/primitive-bad-point.elf $(BUILD)/primitive-bad-width.elf $(BUILD)/primitive-bad-bool.elf $(BUILD)/primitive-bad-factor.elf $(BUILD)/primitive-bad-mode.elf $(BUILD)/primitive-short-pattern.elf $(BUILD)/primitive-bad-invalidate.elf $(BUILD)/primitive-bad-invalidate-count.elf $(BUILD)/primitive-nonincrement.elf $(BUILD)/primitive-truncated.elf
$(BUILD)/primitive_state_tests: tests/primitive_state_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-primitive-state: $(BUILD)/primitive_state_tests

.PHONY: test-public-first-draw
$(BUILD)/primitives_first_draw: tests/optional/primitives_first_draw.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-first-draw: $(APP) $(BUILD)/primitives_first_draw
	$(PYTHON) tests/optional/primitives_first_draw.py $(APP) $(BUILD)/primitives_first_draw "$(PRIMITIVES_ELF)"

test: test-primitive-state

.PHONY: test-ppu-vmx-layout-042
test: test-ppu-vmx-layout-042
test-ppu-vmx-layout-042: $(BUILD)/ppu_vmx_layout_042_tests
	$(BUILD)/ppu_vmx_layout_042_tests
$(BUILD)/ppu_vmx_layout_042_tests: tests/ppu_vmx_layout_042_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-point-bridge test-owned-point-renderer
$(BUILD)/point_bridge_tests: tests/point_bridge_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-point-bridge: $(APP) $(BUILD)/point_bridge_tests
	@set -e; for mode in normal after-flip after-draw bad-begin bad-count bad-index-wrap no-end alias bad-shader two two-bad-position two-bad-range two-flip two-state; do \
		$(PYTHON) tools/make_point_bridge_fixture.py $(BUILD)/point-$$mode.elf --mode $$mode; \
	done
	! $(APP) --lv2-cell-page-gcm-point-bridge $(BUILD)/point-normal.elf > $(BUILD)/point-default-no-renderer.txt
	grep -Fx 'rsx.point_bridge renderer_calls=0 committed_draws=0 renderer_missing=1 renderer_refused=0 padding_refused=0 frame=0' $(BUILD)/point-default-no-renderer.txt
	$(BUILD)/point_bridge_tests $(BUILD)/point-normal.elf $(BUILD)/point-after-flip.elf $(BUILD)/point-after-draw.elf $(BUILD)/point-bad-begin.elf $(BUILD)/point-bad-count.elf $(BUILD)/point-bad-index-wrap.elf $(BUILD)/point-no-end.elf $(BUILD)/point-alias.elf $(BUILD)/point-bad-shader.elf $(BUILD)/point-two.elf $(BUILD)/point-two-bad-position.elf $(BUILD)/point-two-bad-range.elf $(BUILD)/point-two-flip.elf $(BUILD)/point-two-state.elf

# Optional real, separately audited software renderer adapter. No renderer
# is linked into the default app. Apply the independent adapter delta first.
$(BUILD)/owned_point_renderer_tests: tests/point_bridge_tests.cpp $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DCELLSEED_TEST_POINT_RENDERER $< $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp $(LDFLAGS) $(LDLIBS) -o $@
test-owned-point-renderer: test-point-bridge $(BUILD)/owned_point_renderer_tests
	$(BUILD)/owned_point_renderer_tests $(BUILD)/point-normal.elf $(BUILD)/point-after-flip.elf $(BUILD)/point-after-draw.elf $(BUILD)/point-bad-begin.elf $(BUILD)/point-bad-count.elf $(BUILD)/point-bad-index-wrap.elf $(BUILD)/point-no-end.elf $(BUILD)/point-alias.elf $(BUILD)/point-bad-shader.elf $(BUILD)/point-two.elf $(BUILD)/point-two-bad-position.elf $(BUILD)/point-two-bad-range.elf $(BUILD)/point-two-flip.elf $(BUILD)/point-two-state.elf

.PHONY: test-public-point-bridge
$(BUILD)/primitives_point_bridge: tests/optional/primitives_point_bridge.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-point-bridge: $(APP) $(BUILD)/primitives_point_bridge
	$(PYTHON) tests/optional/primitives_point_bridge.py $(APP) $(BUILD)/primitives_point_bridge "$(PRIMITIVES_ELF)"


.PHONY: test-event-timed
test: test-event-timed
$(BUILD)/lv2_event_timed_tests: tests/lv2_event_timed_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@
test-event-timed: $(APP) $(BUILD)/lv2_event_timed_tests
	$(BUILD)/lv2_event_timed_tests
	$(PYTHON) tests/test_event_timed_cli.py $(APP) -v
$(BUILD)/inspect_public_event_timed: tools/inspect_public_event_timed.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@

test: test-owned-point-renderer


.PHONY: test-ppu-vmx-cmp-043
test: test-ppu-vmx-cmp-043
test-ppu-vmx-cmp-043: $(BUILD)/ppu_vmx_cmp_043_tests
	$(BUILD)/ppu_vmx_cmp_043_tests
$(BUILD)/ppu_vmx_cmp_043_tests: tests/ppu_vmx_cmp_043_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-event-cancel
test: test-event-cancel
$(BUILD)/lv2_event_cancel_tests: tests/lv2_event_cancel_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@
test-event-cancel: $(APP) $(BUILD)/lv2_event_cancel_tests
	$(BUILD)/lv2_event_cancel_tests
	$(PYTHON) tests/test_event_cancel_cli.py $(APP) -v
$(BUILD)/inspect_public_event_cancel: tools/inspect_public_event_cancel.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@

.PHONY: test-owned-headless-flip
$(BUILD)/headless_flip_tests: tests/headless_flip_tests.cpp $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp $(LDFLAGS) $(LDLIBS) -o $@
test-owned-headless-flip: $(BUILD)/headless_flip_tests
	@set -e; for mode in flip-good flip-wrong-id flip-wrong-desc flip-early flip-unknown flip-second-fail flip-duplicate flip-no-reset; do \
		$(PYTHON) tools/make_point_bridge_fixture.py $(BUILD)/point-$$mode.elf --mode $$mode; \
	done
	$(BUILD)/headless_flip_tests $(BUILD)/point-flip-good.elf $(BUILD)/point-flip-wrong-id.elf $(BUILD)/point-flip-wrong-desc.elf $(BUILD)/point-flip-early.elf $(BUILD)/point-flip-unknown.elf $(BUILD)/point-flip-second-fail.elf $(BUILD)/point-flip-duplicate.elf $(BUILD)/point-flip-no-reset.elf


.PHONY: test-ppu-vmx-align-044
test: test-ppu-vmx-align-044
test-ppu-vmx-align-044: $(BUILD)/ppu_vmx_align_044_tests
	$(BUILD)/ppu_vmx_align_044_tests
$(BUILD)/ppu_vmx_align_044_tests: tests/ppu_vmx_align_044_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/memory.o $(BUILD)/ppu.o $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_ppu_thread_pair: tools/inspect_ppu_thread_pair.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@
$(BUILD)/inspect_public_thread_create: tools/inspect_public_thread_create.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@
.PHONY: test-ppu-thread-pair
test: test-ppu-thread-pair
test-ppu-thread-pair: $(BUILD)/inspect_ppu_thread_pair
	$(PYTHON) tests/test_ppu_thread_pair.py $(BUILD)/inspect_ppu_thread_pair -v

test: test-owned-headless-flip

.PHONY: test-public-draw-prefix
$(BUILD)/primitives_draw_prefix: tests/optional/primitives_draw_prefix.cpp $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp $(LDFLAGS) $(LDLIBS) -o $@
test-public-draw-prefix: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"' "$(PRIMITIVES_ELF)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)"


.PHONY: test-spu-controls-045
test: test-spu-controls-045
test-spu-controls-045: $(BUILD)/spu_controls_045_tests
	$(BUILD)/spu_controls_045_tests
$(BUILD)/spu_controls_045_tests: tests/spu_controls_045_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_controls_045: tools/inspect_public_spu_controls_045.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_legacy_046: tools/inspect_public_spu_legacy_046.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_ppu_thread_tls: tools/inspect_ppu_thread_tls.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@
$(BUILD)/ppu_worker_memory_tests: tests/ppu_worker_memory_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@
.PHONY: test-ppu-thread-tls
test: test-ppu-thread-tls
test-ppu-thread-tls: $(BUILD)/inspect_ppu_thread_tls $(BUILD)/ppu_worker_memory_tests
	$(BUILD)/ppu_worker_memory_tests
	$(PYTHON) tests/test_ppu_thread_tls.py $(BUILD)/inspect_ppu_thread_tls -v

# Third prefix oracle uses independent Vulkan actual guest-input raw RGBA,
# not the renderer under test. Reference artifact is external; hash checked.
.PHONY: test-public-draw-prefix-three
test-public-draw-prefix-three: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"; assert hashlib.sha256(open(sys.argv[2],"rb").read()).hexdigest()=="bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401"' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)"

.PHONY: test-lv2-thread-pair
test: test-lv2-thread-pair
$(BUILD)/lv2_thread_pair_tests: tests/lv2_thread_pair_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-thread-pair: $(APP) $(BUILD)/lv2_thread_pair_tests
	$(PYTHON) -B tests/test_lv2_thread_pair.py $(APP) $(BUILD)/lv2_thread_pair_tests

# Fourth prefix oracle uses independent SHA-pinned Vulkan raw RGBA.
.PHONY: test-public-draw-prefix-four
test-public-draw-prefix-four: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)"

.PHONY: test-spu-halfword-link-047
test: test-spu-halfword-link-047
test-spu-halfword-link-047: $(BUILD)/spu_halfword_link_047
	$(BUILD)/spu_halfword_link_047
$(BUILD)/spu_halfword_link_047: tests/spu_halfword_link_047.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_halfword_link_047: tools/inspect_public_spu_halfword_link_047.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-lv2-pair-flags
test: test-lv2-pair-flags
$(BUILD)/lv2_pair_flags_tests: tests/lv2_pair_flags_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-pair-flags: $(APP) $(BUILD)/lv2_pair_flags_tests
	$(PYTHON) -B tests/test_lv2_pair_flags.py $(APP) $(BUILD)/lv2_pair_flags_tests

# Fifth original TRIANGLES prefix, independent exact raw RGBA reference.
.PHONY: test-public-draw-prefix-five
test-public-draw-prefix-five: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1","0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)"

.PHONY: test-spu-dfm-048
test: test-spu-dfm-048
test-spu-dfm-048: $(BUILD)/spu_dfm_048_driver
	$(PYTHON) tests/test_spu_dfm_048.py $(BUILD)/spu_dfm_048_driver
$(BUILD)/spu_dfm_048_driver: tests/spu_dfm_048_driver.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_dfm_048: tools/inspect_public_spu_dfm_048.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-public-pair-sync
$(BUILD)/inspect_public_pair_sync: tools/inspect_public_pair_sync.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-pair-sync: $(APP) $(BUILD)/inspect_public_pair_sync
	$(PYTHON) -B tools/verify_public_pair_sync.py $(APP) "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)" --observer $(BUILD)/inspect_public_pair_sync

.PHONY: test-lv2-pair-mutex
test: test-lv2-pair-mutex
$(BUILD)/lv2_pair_mutex_tests: tests/lv2_pair_mutex_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-pair-mutex: $(APP) $(BUILD)/lv2_pair_mutex_tests
	$(PYTHON) -B tests/test_lv2_pair_mutex.py $(APP) $(BUILD)/lv2_pair_mutex_tests

# Sixth original TRIANGLE_STRIP prefix, independent exact raw RGBA reference.
.PHONY: test-public-draw-prefix-six
test-public-draw-prefix-six: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1","0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4","336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)"

.PHONY: test-spu-inbound-mailbox-049
test: test-spu-inbound-mailbox-049
test-spu-inbound-mailbox-049: $(BUILD)/spu_inbound_mailbox_049
	$(BUILD)/spu_inbound_mailbox_049
$(BUILD)/spu_inbound_mailbox_049: tests/spu_inbound_mailbox_049.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_mailbox_049: tools/inspect_public_spu_mailbox_049.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-frds-049
test: test-spu-frds-049
test-spu-frds-049: $(BUILD)/spu_frds_049_driver
	$(PYTHON) tests/test_spu_frds_049.py $(BUILD)/spu_frds_049_driver
$(BUILD)/spu_frds_049_driver: tests/spu_frds_049_driver.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_frds_049: tools/inspect_public_spu_frds_049.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-public-nested-sync
$(BUILD)/inspect_public_nested_sync: tools/inspect_public_nested_sync.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-nested-sync: $(APP) $(BUILD)/inspect_public_nested_sync
	$(PYTHON) -B tools/verify_public_nested_sync.py $(APP) "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)" --observer $(BUILD)/inspect_public_nested_sync

.PHONY: test-lv2-nested-thread
test: test-lv2-nested-thread
$(BUILD)/lv2_nested_thread_tests: tests/lv2_nested_thread_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-nested-thread: $(APP) $(BUILD)/lv2_nested_thread_tests
	$(PYTHON) -B tests/test_lv2_nested_thread.py $(APP) $(BUILD)/lv2_nested_thread_tests

# Seventh original TRIANGLE_FAN prefix, independent exact raw RGBA reference.
.PHONY: test-public-draw-prefix-seven
test-public-draw-prefix-seven: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1","0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4","336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b","99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)"

.PHONY: test-spu-outbound-mailbox-050
test: test-spu-outbound-mailbox-050
test-spu-outbound-mailbox-050: $(BUILD)/spu_outbound_mailbox_050
	$(BUILD)/spu_outbound_mailbox_050
$(BUILD)/spu_outbound_mailbox_050: tests/spu_outbound_mailbox_050.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_outbound_050: tools/inspect_public_spu_outbound_050.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-dfm-invalid-050
test: test-spu-dfm-invalid-050
test-spu-dfm-invalid-050: $(BUILD)/spu_dfm_048_driver
	$(PYTHON) tests/test_spu_dfm_invalid_050.py $(BUILD)/spu_dfm_048_driver
$(BUILD)/inspect_public_spu_dfm_invalid_050: tools/inspect_public_spu_dfm_invalid_050.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-public-sibling-sync
$(BUILD)/inspect_public_sibling_sync: tools/inspect_public_sibling_sync.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-sibling-sync: $(APP) $(BUILD)/inspect_public_sibling_sync
	$(PYTHON) -B tools/verify_public_sibling_sync.py $(APP) "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)" --observer $(BUILD)/inspect_public_sibling_sync

.PHONY: test-lv2-sibling-thread
test: test-lv2-sibling-thread
$(BUILD)/lv2_sibling_thread_tests: tests/lv2_sibling_thread_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-sibling-thread: $(APP) $(BUILD)/lv2_sibling_thread_tests
	$(PYTHON) -B tests/test_lv2_sibling_thread.py $(APP) $(BUILD)/lv2_sibling_thread_tests

# Eighth original QUAD_STRIP prefix, independent exact raw RGBA reference.
# Full default includes all earlier controls. Set PREFIX_SANITIZER_SUBSET=1
# for explicitly reported narrower sanitizer suite (not full coverage).
.PHONY: test-public-draw-prefix-eight
test-public-draw-prefix-eight: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1","0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4","336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b","99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34","77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)" $(if $(filter 1,$(PREFIX_SANITIZER_SUBSET)),--sanitizer-subset)

.PHONY: test-spu-dsync-051
test: test-spu-dsync-051
test-spu-dsync-051: $(BUILD)/spu_dsync_051
	$(BUILD)/spu_dsync_051
$(BUILD)/spu_dsync_051: tests/spu_dsync_051.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_dsync_051: tools/inspect_public_spu_dsync_051.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-frds-canonical-051
test: test-spu-frds-canonical-051
test-spu-frds-canonical-051: $(BUILD)/spu_frds_049_driver
	$(PYTHON) tests/test_spu_frds_canonical_051.py $(BUILD)/spu_frds_049_driver
$(BUILD)/inspect_public_spu_frds_canonical_051: tools/inspect_public_spu_frds_canonical_051.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-public-third-sibling-sync
$(BUILD)/inspect_public_third_sibling_sync: tools/inspect_public_third_sibling_sync.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-third-sibling-sync: $(APP) $(BUILD)/inspect_public_third_sibling_sync
	$(PYTHON) -B tools/verify_public_third_sibling_sync.py $(APP) "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)" --observer $(BUILD)/inspect_public_third_sibling_sync

.PHONY: test-lv2-third-sibling
test: test-lv2-third-sibling
$(BUILD)/lv2_third_sibling_tests: tests/lv2_third_sibling_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-third-sibling: $(APP) $(BUILD)/lv2_third_sibling_tests
	$(PYTHON) -B tests/test_lv2_third_sibling.py $(APP) $(BUILD)/lv2_third_sibling_tests
# Ninth original QUADS prefix, independent exact raw RGBA reference.
# Full default includes all earlier controls. Set PREFIX_SANITIZER_SUBSET=1
# for explicitly reported narrower sanitizer suite (not full coverage).
.PHONY: test-public-draw-prefix-nine
test-public-draw-prefix-nine: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1","0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4","336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b","99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34","77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5","01170365e1cfa26b38584e8906d5342cb3b85afc330b72c04d2a5fc992c4210f"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)" "$(QUADS_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)" "$(QUADS_RGBA)" $(if $(filter 1,$(PREFIX_SANITIZER_SUBSET)),--sanitizer-subset)
.PHONY: test-public-fourth-sibling-sync test-lv2-fourth-sibling
test: test-lv2-fourth-sibling
$(BUILD)/inspect_public_fourth_sibling_sync: tools/inspect_public_fourth_sibling_sync.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-fourth-sibling-sync: $(APP) $(BUILD)/inspect_public_fourth_sibling_sync
	$(PYTHON) -B tools/verify_public_fourth_sibling_sync.py $(APP) "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)" --observer $(BUILD)/inspect_public_fourth_sibling_sync
$(BUILD)/lv2_fourth_sibling_tests: tests/lv2_fourth_sibling_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-fourth-sibling: $(APP) $(BUILD)/lv2_fourth_sibling_tests
	$(PYTHON) -B tests/test_lv2_fourth_sibling.py $(APP) $(BUILD)/lv2_fourth_sibling_tests


.PHONY: test-spu-fesd-052
test: test-spu-fesd-052
test-spu-fesd-052: $(BUILD)/spu_fesd_052_driver
	$(PYTHON) tests/test_spu_fesd_052.py $(BUILD)/spu_fesd_052_driver
$(BUILD)/spu_fesd_052_driver: tests/spu_fesd_052_driver.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_fesd_052: tools/inspect_public_spu_fesd_052.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-interrupt-mailbox-052
test: test-spu-interrupt-mailbox-052
test-spu-interrupt-mailbox-052: $(BUILD)/spu_interrupt_mailbox_052
	$(BUILD)/spu_interrupt_mailbox_052
$(BUILD)/spu_interrupt_mailbox_052: tests/spu_interrupt_mailbox_052.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_interrupt_052: tools/inspect_public_spu_interrupt_052.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_fpu_host_052: tools/inspect_public_spu_fpu_host_052.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-public-fifth-sibling-sync test-lv2-fifth-sibling
test: test-lv2-fifth-sibling
$(BUILD)/inspect_public_fifth_sibling_sync: tools/inspect_public_fifth_sibling_sync.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-fifth-sibling-sync: $(APP) $(BUILD)/inspect_public_fifth_sibling_sync
	$(PYTHON) -B tools/verify_public_fifth_sibling_sync.py $(APP) "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)" --observer $(BUILD)/inspect_public_fifth_sibling_sync
$(BUILD)/lv2_fifth_sibling_tests: tests/lv2_fifth_sibling_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-fifth-sibling: $(APP) $(BUILD)/lv2_fifth_sibling_tests
	$(PYTHON) -B tests/test_lv2_fifth_sibling.py $(APP) $(BUILD)/lv2_fifth_sibling_tests


.PHONY: test-spu-printf-event-053
test: test-spu-printf-event-053
test-spu-printf-event-053: $(BUILD)/spu_printf_event_053
	$(BUILD)/spu_printf_event_053
$(BUILD)/spu_printf_event_053: tests/spu_printf_event_053.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_printf_event_053: tools/inspect_public_spu_printf_event_053.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_public_spu_printf_events_054: tools/inspect_public_spu_printf_events_054.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-ppu-stwx-055
test: test-ppu-stwx-055
test-ppu-stwx-055: $(BUILD)/ppu_stwx_055
	$(BUILD)/ppu_stwx_055
$(BUILD)/ppu_stwx_055: tests/ppu_stwx_055.cpp $(BUILD)/ppu.o $(BUILD)/memory.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/ppu.o $(BUILD)/memory.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/ppu_stwx_qemu_055: tests/ppu_stwx_qemu_055.cpp $(BUILD)/ppu.o $(BUILD)/memory.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/ppu.o $(BUILD)/memory.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_stwx_055: tools/inspect_public_stwx_055.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


# Tenth original BACK FILL POLYGON prefix; smooth polygon intentionally refused.
# Full default includes all earlier controls. Set PREFIX_SANITIZER_SUBSET=1
# for explicitly reported narrower sanitizer suite (not full coverage).
.PHONY: test-public-draw-prefix-ten
test-public-draw-prefix-ten: $(BUILD)/primitives_draw_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1","0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4","336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b","99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34","77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5","01170365e1cfa26b38584e8906d5342cb3b85afc330b72c04d2a5fc992c4210f","82690a5c32ad7277c512588be44fa86a6dc69b99cb1889707515da2538be28dc"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)" "$(QUADS_RGBA)" "$(POLYGON_FILL_RGBA)"
	$(BUILD)/primitives_draw_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)" "$(QUADS_RGBA)" "$(POLYGON_FILL_RGBA)" $(if $(filter 1,$(PREFIX_SANITIZER_SUBSET)),--sanitizer-subset)


.PHONY: test-public-thread-exit-wrap test-lv2-thread-exit-wrap
test: test-lv2-thread-exit-wrap
$(BUILD)/inspect_public_thread_exit_wrap: tools/inspect_public_thread_exit_wrap.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-thread-exit-wrap: $(APP) $(BUILD)/inspect_public_thread_exit_wrap
	$(PYTHON) -B tools/verify_public_thread_exit_wrap.py $(APP) $(BUILD)/inspect_public_thread_exit_wrap "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_thread_exit_wrap_tests: tests/lv2_thread_exit_wrap_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-thread-exit-wrap: $(APP) $(BUILD)/lv2_thread_exit_wrap_tests
	$(PYTHON) -B tests/test_lv2_thread_exit_wrap.py $(APP) $(BUILD)/lv2_thread_exit_wrap_tests


$(BUILD)/inspect_public_spu_fesd_nan_056: tools/inspect_public_spu_fesd_nan_056.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fesd-nan-056
test: test-spu-fesd-nan-056
test-spu-fesd-nan-056: $(BUILD)/spu_fesd_nan_056_driver
	$(PYTHON) tests/test_spu_fesd_nan_056.py $(BUILD)/spu_fesd_nan_056_driver
$(BUILD)/spu_fesd_nan_056_driver: tests/spu_fesd_nan_056_driver.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-public-static1-trace
$(BUILD)/static1_guest_trace: tests/optional/static1_guest_trace.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-static1-trace: $(BUILD)/static1_guest_trace $(BUILD)/static1_process_params
	$(PYTHON) tests/optional/static1_guest_trace.py $(BUILD)/static1_guest_trace $(BUILD)/static1_process_params "$(STATIC1_ELF)"
$(BUILD)/static1_process_params: tests/optional/static1_process_params.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-public-zombie-master test-lv2-zombie-master
test: test-lv2-zombie-master
$(BUILD)/inspect_public_zombie_master: tools/inspect_public_zombie_master.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-zombie-master: $(APP) $(BUILD)/inspect_public_zombie_master
	$(PYTHON) -B tools/verify_public_zombie_master.py $(APP) $(BUILD)/inspect_public_zombie_master "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_zombie_master_tests: tests/lv2_zombie_master_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-zombie-master: $(APP) $(BUILD)/lv2_zombie_master_tests
	$(PYTHON) -B tests/test_lv2_zombie_master.py $(APP) $(BUILD)/lv2_zombie_master_tests


$(BUILD)/inspect_public_spu_fesd_snan_057: tools/inspect_public_spu_fesd_snan_057.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fesd-snan-057
test: test-spu-fesd-snan-057
test-spu-fesd-snan-057: $(BUILD)/spu_fesd_snan_057_driver
	$(PYTHON) tests/test_spu_fesd_snan_057.py $(BUILD)/spu_fesd_snan_057_driver
$(BUILD)/spu_fesd_snan_057_driver: tests/spu_fesd_snan_057_driver.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-large-user-arena
$(BUILD)/large_user_arena_tests: tests/large_user_arena_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-large-user-arena: $(BUILD)/large_user_arena_tests
	$(BUILD)/large_user_arena_tests
.PHONY: test-public-static1-large-arena
test-public-static1-large-arena: test-large-user-arena test-public-static1-trace
	$(PYTHON) tests/optional/static1_large_arena.py $(BUILD)/static1_guest_trace "$(STATIC1_ELF)"
test: test-large-user-arena


# Explicit experimental ideal-smooth polygon route. Raw rational-model
# reference is intentionally distinct from the independently pinned exact
# host Vulkan scope images. Default exact-only target remains unchanged.
$(BUILD)/primitives_experimental_prefix: tests/optional/primitives_experimental_prefix.cpp $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-experimental-ideal-smooth-prefix
test-public-experimental-ideal-smooth-prefix: $(BUILD)/primitives_experimental_prefix
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b","bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401","f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1","0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4","336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b","99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34","77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5","01170365e1cfa26b38584e8906d5342cb3b85afc330b72c04d2a5fc992c4210f","82690a5c32ad7277c512588be44fa86a6dc69b99cb1889707515da2538be28dc","57563a6addd0ac937e903b6af6cd3f4ff2bd150d7f6fdf5b4fd9d630035d72e6","2cff5f745892e4ccae2e2fafc04811ae22c5c22a7fee5ff6ff0d4763d02b6d80","f2a5133e3ef3f3cf1725f5a84fbda2b413765b24cce0c35a043fa5f4d0c53abf","c2e93314366ff453a87f7668ff11da51607912abe7223f8b1154430a6dd02079","360ca052bc9d5d97a94d138e44d55ecdc5690237cd2aefe14a092c1298e97f21"]' "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)" "$(QUADS_RGBA)" "$(POLYGON_FILL_RGBA)" "$(IDEAL_SMOOTH_RGBA)" "$(IDEAL_SMOOTH_DEPTH)" "$(POLYGON_POINT_RGBA)" "$(POLYGON_LINE_RGBA)" "$(POLYGON_STIPPLE_RGBA)"
	$(BUILD)/primitives_experimental_prefix "$(PRIMITIVES_ELF)" "$(LINE_STRIP_RGBA)" "$(LINE_LOOP_RGBA)" "$(TRIANGLES_RGBA)" "$(TRIANGLE_STRIP_RGBA)" "$(TRIANGLE_FAN_RGBA)" "$(QUAD_STRIP_RGBA)" "$(QUADS_RGBA)" "$(POLYGON_FILL_RGBA)" "$(IDEAL_SMOOTH_RGBA)" "$(IDEAL_SMOOTH_DEPTH)" "$(POLYGON_POINT_RGBA)" "$(POLYGON_LINE_RGBA)" "$(POLYGON_STIPPLE_RGBA)" $(if $(filter 1,$(PREFIX_TWO_FRAME)),$(if $(filter 1,$(PREFIX_SANITIZER_SUBSET)),--two-frame-subset,--two-frame),$(if $(filter 1,$(PREFIX_EXPERIMENTAL_HEADLESS)),$(if $(filter 1,$(PREFIX_SANITIZER_SUBSET)),--headless-flip-subset,--headless-flip),$(if $(filter 1,$(PREFIX_SANITIZER_SUBSET)),--sanitizer-subset)))


$(BUILD)/inspect_public_spu_printf_sink_058: tools/inspect_public_spu_printf_sink_058.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-printf-sink-058
test: test-spu-printf-sink-058
test-spu-printf-sink-058: $(BUILD)/spu_printf_event_053
	$(BUILD)/spu_printf_event_053 --extended-sink


.PHONY: test-gcm-debug-output
$(BUILD)/gcm_debug_output_tests: tests/gcm_debug_output_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-debug-output: $(BUILD)/gcm_debug_output_tests
	$(PYTHON) tests/gcm_debug_output.py $(BUILD)/gcm_debug_output_tests
test: test-gcm-debug-output
.PHONY: test-public-static1-debug-output
test-public-static1-debug-output: test-gcm-debug-output test-public-static1-large-arena
	$(PYTHON) tests/optional/static1_debug_output.py $(BUILD)/static1_guest_trace "$(STATIC1_ELF)"


.PHONY: test-public-detached-reuse test-lv2-detached-reuse
test: test-lv2-detached-reuse
$(BUILD)/inspect_public_detached_reuse: tools/inspect_public_detached_reuse.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-detached-reuse: $(APP) $(BUILD)/inspect_public_detached_reuse
	$(PYTHON) -B tools/verify_public_detached_reuse.py $(APP) $(BUILD)/inspect_public_detached_reuse "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_detached_reuse_tests: tests/lv2_detached_reuse_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-detached-reuse: $(APP) $(BUILD)/lv2_detached_reuse_tests
	$(PYTHON) -B tests/test_lv2_detached_reuse.py $(APP) $(BUILD)/lv2_detached_reuse_tests


.PHONY: test-public-detached-pair test-lv2-detached-pair
test: test-lv2-detached-pair
$(BUILD)/inspect_public_detached_pair: tools/inspect_public_detached_pair.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-detached-pair: $(APP) $(BUILD)/inspect_public_detached_pair
	$(PYTHON) -B tools/verify_public_detached_pair.py $(APP) $(BUILD)/inspect_public_detached_pair "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_detached_pair_tests: tests/lv2_detached_pair_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-detached-pair: $(APP) $(BUILD)/lv2_detached_pair_tests
	$(PYTHON) -B tests/test_lv2_detached_pair.py $(APP) $(BUILD)/lv2_detached_pair_tests


$(BUILD)/inspect_public_spu_addx_059: tools/inspect_public_spu_addx_059.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-addx-059
test: test-spu-addx-059
test-spu-addx-059: $(BUILD)/spu_addx_059
	$(BUILD)/spu_addx_059
$(BUILD)/spu_addx_059: tests/spu_addx_059.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_public_spu_addx_carry_060: tools/inspect_public_spu_addx_carry_060.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-addx-carry-060
test: test-spu-addx-carry-060
test-spu-addx-carry-060: $(BUILD)/spu_addx_carry_060
	$(BUILD)/spu_addx_carry_060
$(BUILD)/spu_addx_carry_060: tests/spu_addx_carry_060.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-gcm-tiled-pitch
$(BUILD)/gcm_tiled_pitch_tests: tests/gcm_tiled_pitch_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-tiled-pitch: $(BUILD)/gcm_tiled_pitch_tests
	$(PYTHON) tests/gcm_tiled_pitch.py $(BUILD)/gcm_tiled_pitch_tests
test: test-gcm-tiled-pitch
.PHONY: test-public-static1-tiled-pitch
test-public-static1-tiled-pitch: test-gcm-tiled-pitch test-public-static1-debug-output
	$(PYTHON) tests/optional/static1_tiled_pitch.py $(BUILD)/static1_guest_trace "$(STATIC1_ELF)"


.PHONY: test-public-detached-trio test-lv2-detached-trio
test: test-lv2-detached-trio
$(BUILD)/inspect_public_detached_trio: tools/inspect_public_detached_trio.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-detached-trio: $(APP) $(BUILD)/inspect_public_detached_trio
	$(PYTHON) -B tools/verify_public_detached_trio.py $(APP) $(BUILD)/inspect_public_detached_trio "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_detached_trio_tests: tests/lv2_detached_trio_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-detached-trio: $(APP) $(BUILD)/lv2_detached_trio_tests
	$(PYTHON) -B tests/test_lv2_detached_trio.py $(APP) $(BUILD)/lv2_detached_trio_tests


.PHONY: test-public-detached-quartet test-lv2-detached-quartet
test: test-lv2-detached-quartet
$(BUILD)/inspect_public_detached_quartet: tools/inspect_public_detached_quartet.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-detached-quartet: $(APP) $(BUILD)/inspect_public_detached_quartet
	$(PYTHON) -B tools/verify_public_detached_quartet.py $(APP) $(BUILD)/inspect_public_detached_quartet "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_detached_quartet_tests: tests/lv2_detached_quartet_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-detached-quartet: $(APP) $(BUILD)/lv2_detached_quartet_tests
	$(PYTHON) -B tests/test_lv2_detached_quartet.py $(APP) $(BUILD)/lv2_detached_quartet_tests


$(BUILD)/inspect_public_spu_fesd_negative_qnan_061: tools/inspect_public_spu_fesd_negative_qnan_061.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fesd-negative-qnan-061
test: test-spu-fesd-negative-qnan-061
test-spu-fesd-negative-qnan-061: $(BUILD)/spu_fesd_negative_qnan_061_driver
	$(PYTHON) tests/test_spu_fesd_negative_qnan_061.py $(BUILD)/spu_fesd_negative_qnan_061_driver
$(BUILD)/spu_fesd_negative_qnan_061_driver: tests/spu_fesd_negative_qnan_061_driver.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_public_spu_fesd_negative_canonical_062: tools/inspect_public_spu_fesd_negative_canonical_062.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fesd-negative-canonical-062
test: test-spu-fesd-negative-canonical-062
test-spu-fesd-negative-canonical-062: $(BUILD)/spu_fesd_negative_canonical_062_driver
	$(PYTHON) tests/test_spu_fesd_negative_canonical_062.py $(BUILD)/spu_fesd_negative_canonical_062_driver
$(BUILD)/spu_fesd_negative_canonical_062_driver: tests/spu_fesd_negative_canonical_062_driver.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-gcm-tile-info
$(BUILD)/gcm_tile_info_tests: tests/gcm_tile_info_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-tile-info: $(BUILD)/gcm_tile_info_tests
	$(PYTHON) tests/gcm_tile_info.py $(BUILD)/gcm_tile_info_tests
test: test-gcm-tile-info
.PHONY: test-public-static1-tile-info
test-public-static1-tile-info: test-gcm-tile-info test-public-static1-tiled-pitch
	$(PYTHON) tests/optional/static1_tile_info.py $(BUILD)/static1_guest_trace "$(STATIC1_ELF)"


.PHONY: test-gcm-bind-tile
$(BUILD)/gcm_bind_tile_tests: tests/gcm_bind_tile_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-bind-tile: $(BUILD)/gcm_bind_tile_tests
	$(PYTHON) tests/gcm_bind_tile.py $(BUILD)/gcm_bind_tile_tests
test: test-gcm-bind-tile
.PHONY: test-public-static1-bind-tile
test-public-static1-bind-tile: test-gcm-bind-tile test-public-static1-tile-info
	$(PYTHON) tests/optional/static1_bind_tile.py $(BUILD)/static1_guest_trace "$(STATIC1_ELF)"


# Explicit original experiment headless flip, never the default exact or CLI path.
.PHONY: test-public-experimental-headless-flip
test-public-experimental-headless-flip: PREFIX_EXPERIMENTAL_HEADLESS=1
test-public-experimental-headless-flip: test-public-experimental-ideal-smooth-prefix


.PHONY: test-public-joinable-wave test-lv2-joinable-wave
test: test-lv2-joinable-wave
$(BUILD)/inspect_public_joinable_wave: tools/inspect_public_joinable_wave.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-joinable-wave: $(APP) $(BUILD)/inspect_public_joinable_wave
	$(PYTHON) -B tools/verify_public_joinable_wave.py $(APP) $(BUILD)/inspect_public_joinable_wave "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_joinable_wave_tests: tests/lv2_joinable_wave_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-joinable-wave: $(APP) $(BUILD)/lv2_joinable_wave_tests
	$(PYTHON) -B tests/test_lv2_joinable_wave.py $(APP) $(BUILD)/lv2_joinable_wave_tests


$(BUILD)/inspect_public_spu_fesd_negative_snan_063: tools/inspect_public_spu_fesd_negative_snan_063.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fesd-negative-snan-063
test: test-spu-fesd-negative-snan-063
test-spu-fesd-negative-snan-063: $(BUILD)/spu_fesd_negative_snan_063_driver
	$(PYTHON) tests/test_spu_fesd_negative_snan_063.py $(BUILD)/spu_fesd_negative_snan_063_driver
$(BUILD)/spu_fesd_negative_snan_063_driver: tests/spu_fesd_negative_snan_063_driver.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_public_spu_printf_sink_064: tools/inspect_public_spu_printf_sink_064.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-printf-sink-064
test: test-spu-printf-sink-064
test-spu-printf-sink-064: $(BUILD)/spu_printf_event_053
	$(BUILD)/spu_printf_event_053 --large-sink


.PHONY: test-gcm-depth-tile-metadata
$(BUILD)/gcm_depth_tile_metadata_tests: tests/gcm_depth_tile_metadata_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-depth-tile-metadata: $(BUILD)/gcm_depth_tile_metadata_tests
	$(PYTHON) tests/gcm_depth_tile_metadata.py $(BUILD)/gcm_depth_tile_metadata_tests
test: test-gcm-depth-tile-metadata
.PHONY: test-public-static1-depth-tile-metadata
test-public-static1-depth-tile-metadata: test-gcm-depth-tile-metadata test-public-static1-bind-tile
	$(PYTHON) tests/optional/static1_depth_tile_metadata.py $(BUILD)/static1_guest_trace "$(STATIC1_ELF)"


.PHONY: test-gcm-flip-handler
$(BUILD)/gcm_flip_handler_tests: tests/gcm_flip_handler_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-gcm-flip-handler: $(BUILD)/gcm_flip_handler_tests
	$(PYTHON) tests/gcm_flip_handler.py $(BUILD)/gcm_flip_handler_tests
test: test-gcm-flip-handler
.PHONY: test-public-static1-flip-handler
test-public-static1-flip-handler: test-gcm-flip-handler test-public-static1-depth-tile-metadata
	$(PYTHON) tests/optional/static1_flip_handler.py $(BUILD)/static1_guest_trace "$(STATIC1_ELF)"


.PHONY: test-public-multi-mutex test-lv2-multi-mutex
test: test-lv2-multi-mutex
$(BUILD)/inspect_public_multi_mutex: tools/inspect_public_multi_mutex.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-multi-mutex: $(APP) $(BUILD)/inspect_public_multi_mutex
	$(PYTHON) -B tools/verify_public_multi_mutex.py $(APP) $(BUILD)/inspect_public_multi_mutex "$(EVENT_FLAG_ELF)" "$(EVENT_FLAG_EXPECTED)"
$(BUILD)/lv2_multi_mutex_tests: tests/lv2_multi_mutex_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-multi-mutex: $(APP) $(BUILD)/lv2_multi_mutex_tests
	$(PYTHON) -B tests/test_lv2_multi_mutex.py $(APP) $(BUILD)/lv2_multi_mutex_tests


.PHONY: test-public-experimental-two-frame
test-public-experimental-two-frame: PREFIX_TWO_FRAME=1
test-public-experimental-two-frame: test-public-experimental-ideal-smooth-prefix


.PHONY: test-spu-printf-drain-065
test: test-spu-printf-drain-065
test-spu-printf-drain-065: $(BUILD)/spu_printf_event_053
	$(BUILD)/spu_printf_event_053 --drainable-sink

$(BUILD)/inspect_public_spu_printf_drain_065: tools/inspect_public_spu_printf_drain_065.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_public_spu_sfh_066: tools/inspect_public_spu_sfh_066.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-sfh-066
test: test-spu-sfh-066
test-spu-sfh-066: $(BUILD)/spu_sfh_066
	$(BUILD)/spu_sfh_066
$(BUILD)/spu_sfh_066: tests/spu_sfh_066.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


$(BUILD)/inspect_public_spu_sfx_067: tools/inspect_public_spu_sfx_067.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-sfx-067
test: test-spu-sfx-067
test-spu-sfx-067: $(BUILD)/spu_sfx_067
	$(BUILD)/spu_sfx_067
$(BUILD)/spu_sfx_067: tests/spu_sfx_067.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-public-semaphore test-lv2-semaphore
test: test-lv2-semaphore
$(BUILD)/inspect_public_semaphore: tools/inspect_public_semaphore.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore: $(APP) $(BUILD)/inspect_public_semaphore
	$(PYTHON) -B tools/verify_public_semaphore.py $(APP) $(BUILD)/inspect_public_semaphore "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_tests: tests/lv2_semaphore_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore: $(APP) $(BUILD)/lv2_semaphore_tests
	$(PYTHON) -B tests/test_lv2_semaphore.py $(APP) $(BUILD)/lv2_semaphore_tests


.PHONY: test-public-semaphore-reuse test-lv2-semaphore-reuse
test: test-lv2-semaphore-reuse
$(BUILD)/inspect_public_semaphore_reuse: tools/inspect_public_semaphore_reuse.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore-reuse: $(APP) $(BUILD)/inspect_public_semaphore_reuse
	$(PYTHON) -B tools/verify_public_semaphore_reuse.py $(APP) $(BUILD)/inspect_public_semaphore_reuse "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_reuse_tests: tests/lv2_semaphore_reuse_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore-reuse: $(APP) $(BUILD)/lv2_semaphore_reuse_tests
	$(PYTHON) -B tests/test_lv2_semaphore_reuse.py $(APP) $(BUILD)/lv2_semaphore_reuse_tests


$(BUILD)/static1_live_fifo_validation: tests/optional/static1_live_fifo_validation.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-static1-live-fifo-validation
test-public-static1-live-fifo-validation: $(BUILD)/static1_live_fifo_validation
	$(PYTHON) tests/optional/static1_live_fifo_validation.py $(BUILD)/static1_live_fifo_validation "$(STATIC1_ELF)"


.PHONY: test-public-static1-metadata-prefix
test-public-static1-metadata-prefix: $(BUILD)/static1_live_fifo_validation
	$(PYTHON) tests/optional/static1_live_fifo_validation.py $(BUILD)/static1_live_fifo_validation "$(STATIC1_ELF)" --state-prefix


$(BUILD)/inspect_public_spu_sfx_068: tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-sfx-carry-068
test: test-spu-sfx-carry-068
test-spu-sfx-carry-068: $(BUILD)/spu_sfx_carry_068
	$(BUILD)/spu_sfx_carry_068
$(BUILD)/spu_sfx_carry_068: tests/spu_sfx_carry_068.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-public-semaphore-detached test-lv2-semaphore-detached
test: test-lv2-semaphore-detached
$(BUILD)/inspect_public_semaphore_detached: tools/inspect_public_semaphore_detached.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore-detached: $(APP) $(BUILD)/inspect_public_semaphore_detached
	$(PYTHON) -B tools/verify_public_semaphore_detached.py $(APP) $(BUILD)/inspect_public_semaphore_detached "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_detached_tests: tests/lv2_semaphore_detached_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore-detached: $(APP) $(BUILD)/lv2_semaphore_detached_tests
	$(PYTHON) -B tests/test_lv2_semaphore_detached.py $(APP) $(BUILD)/lv2_semaphore_detached_tests

.PHONY: test-resolve-test-program
test: test-resolve-test-program
test-resolve-test-program:
	$(PYTHON) -B tests/test_resolve_test_program.py


.PHONY: test-spu-printf-drain-069
test: test-spu-printf-drain-069
test-spu-printf-drain-069: $(BUILD)/spu_printf_event_053
	$(BUILD)/spu_printf_event_053 --drainable-sink-2m

$(BUILD)/inspect_public_spu_printf_drain_069: tools/inspect_public_spu_printf_drain_069.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-mpys-070
test: test-spu-mpys-070
test-spu-mpys-070: $(BUILD)/spu_mpys_070
	$(BUILD)/spu_mpys_070
$(BUILD)/spu_mpys_070: tests/spu_mpys_070.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_mpys_070: tools/inspect_public_spu_mpys_070.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@



.PHONY: test-public-semaphore-detached-pair test-lv2-semaphore-detached-pair
test: test-lv2-semaphore-detached-pair
$(BUILD)/inspect_public_semaphore_detached_pair: tools/inspect_public_semaphore_detached_pair.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore-detached-pair: $(APP) $(BUILD)/inspect_public_semaphore_detached_pair
	$(PYTHON) -B tools/verify_public_semaphore_detached_pair.py $(APP) $(BUILD)/inspect_public_semaphore_detached_pair "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_detached_pair_tests: tests/lv2_semaphore_detached_pair_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore-detached-pair: $(APP) $(BUILD)/lv2_semaphore_detached_pair_tests
	$(PYTHON) -B tests/test_lv2_semaphore_detached_pair.py $(APP) $(BUILD)/lv2_semaphore_detached_pair_tests


$(BUILD)/sparse_image_tests: tests/sparse_image_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-sparse-image
test-sparse-image: $(BUILD)/sparse_image_tests
	$(BUILD)/sparse_image_tests
test: test-sparse-image

$(BUILD)/psl1ght_sparse_public: tests/optional/psl1ght_sparse_public.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-sparse
test-public-psl1ght-sparse: $(BUILD)/psl1ght_sparse_public
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_sparse_public "$(PSL1GHT_ELF)"


$(BUILD)/psl1ght_spinlock_init: tests/optional/psl1ght_spinlock_init.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spinlock-init
test-public-psl1ght-spinlock-init: $(BUILD)/psl1ght_spinlock_init
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_spinlock_init "$(PSL1GHT_ELF)"


$(BUILD)/mmapper_reservation_tests: tests/mmapper_reservation_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-mmapper-reservation
test-mmapper-reservation: $(BUILD)/mmapper_reservation_tests
	$(BUILD)/mmapper_reservation_tests
test: test-mmapper-reservation

$(BUILD)/psl1ght_mmapper_reserve: tests/optional/psl1ght_mmapper_reserve.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-mmapper-reserve
test-public-psl1ght-mmapper-reserve: $(BUILD)/psl1ght_mmapper_reserve
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_mmapper_reserve "$(PSL1GHT_ELF)"


.PHONY: test-spu-mpyhh-071
test: test-spu-mpyhh-071
test-spu-mpyhh-071: $(BUILD)/spu_mpyhh_071
	$(BUILD)/spu_mpyhh_071
$(BUILD)/spu_mpyhh_071: tests/spu_mpyhh_071.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_mpyhh_071: tools/inspect_public_spu_mpyhh_071.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@



.PHONY: test-public-semaphore-detached-trio test-lv2-semaphore-detached-trio
test: test-lv2-semaphore-detached-trio
$(BUILD)/inspect_public_semaphore_detached_trio: tools/inspect_public_semaphore_detached_trio.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore-detached-trio: $(APP) $(BUILD)/inspect_public_semaphore_detached_trio
	$(PYTHON) -B tools/verify_public_semaphore_detached_trio.py $(APP) $(BUILD)/inspect_public_semaphore_detached_trio "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_detached_trio_tests: tests/lv2_semaphore_detached_trio_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore-detached-trio: $(APP) $(BUILD)/lv2_semaphore_detached_trio_tests
	$(PYTHON) -B tests/test_lv2_semaphore_detached_trio.py $(APP) $(BUILD)/lv2_semaphore_detached_trio_tests


$(BUILD)/psl1ght_spinlock_lock: tests/optional/psl1ght_spinlock_lock.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spinlock-lock
test-public-psl1ght-spinlock-lock: $(BUILD)/psl1ght_spinlock_lock
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_spinlock_lock "$(PSL1GHT_ELF)"


.PHONY: test-spu-mpyhha-072
test: test-spu-mpyhha-072
test-spu-mpyhha-072: $(BUILD)/spu_mpyhha_072
	$(BUILD)/spu_mpyhha_072
$(BUILD)/spu_mpyhha_072: tests/spu_mpyhha_072.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_mpyhha_072: tools/inspect_public_spu_mpyhha_072.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-printf-drain-073
test: test-spu-printf-drain-073
test-spu-printf-drain-073: $(BUILD)/spu_printf_event_053
	$(BUILD)/spu_printf_event_053 --drainable-sink-4m

$(BUILD)/inspect_public_spu_printf_drain_073: tools/inspect_public_spu_printf_drain_073.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-mpyhhu-074
test: test-spu-mpyhhu-074
test-spu-mpyhhu-074: $(BUILD)/spu_mpyhhu_074
	$(BUILD)/spu_mpyhhu_074
$(BUILD)/spu_mpyhhu_074: tests/spu_mpyhhu_074.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_mpyhhu_074: tools/inspect_public_spu_mpyhhu_074.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@



.PHONY: test-public-semaphore-poster-joinable test-lv2-semaphore-poster-joinable
test: test-lv2-semaphore-poster-joinable
$(BUILD)/inspect_public_semaphore_poster_joinable: tools/inspect_public_semaphore_poster_joinable.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore-poster-joinable: $(APP) $(BUILD)/inspect_public_semaphore_poster_joinable
	$(PYTHON) -B tools/verify_public_semaphore_poster_joinable.py $(APP) $(BUILD)/inspect_public_semaphore_poster_joinable "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_poster_joinable_tests: tests/lv2_semaphore_poster_joinable_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore-poster-joinable: $(APP) $(BUILD)/lv2_semaphore_poster_joinable_tests
	$(PYTHON) -B tests/test_lv2_semaphore_poster_joinable.py $(APP) $(BUILD)/lv2_semaphore_poster_joinable_tests



.PHONY: test-public-semaphore-poster-second test-lv2-semaphore-poster-second
test: test-lv2-semaphore-poster-second
$(BUILD)/inspect_public_semaphore_poster_second: tools/inspect_public_semaphore_poster_second.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore-poster-second: $(APP) $(BUILD)/inspect_public_semaphore_poster_second
	$(PYTHON) -B tools/verify_public_semaphore_poster_second.py $(APP) $(BUILD)/inspect_public_semaphore_poster_second "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_poster_second_tests: tests/lv2_semaphore_poster_second_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore-poster-second: $(APP) $(BUILD)/lv2_semaphore_poster_second_tests
	$(PYTHON) -B tests/test_lv2_semaphore_poster_second.py $(APP) $(BUILD)/lv2_semaphore_poster_second_tests


$(BUILD)/psl1ght_spinlock_unlock: tests/optional/psl1ght_spinlock_unlock.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spinlock-unlock
test-public-psl1ght-spinlock-unlock: $(BUILD)/psl1ght_spinlock_unlock
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_spinlock_unlock "$(PSL1GHT_ELF)"


$(BUILD)/psl1ght_initial_tls: tests/optional/psl1ght_initial_tls.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-initial-tls
test-public-psl1ght-initial-tls: $(BUILD)/psl1ght_initial_tls
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls "$(PSL1GHT_ELF)"


$(BUILD)/psl1ght_mmapper_object: tests/optional/psl1ght_mmapper_object.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-mmapper-object
test-public-psl1ght-mmapper-object: $(BUILD)/psl1ght_mmapper_object
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_mmapper_object "$(PSL1GHT_ELF)"

$(BUILD)/psl1ght_mmapper_map: tests/optional/psl1ght_mmapper_map.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-mmapper-map
test-public-psl1ght-mmapper-map: $(BUILD)/psl1ght_mmapper_map
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_mmapper_map "$(PSL1GHT_ELF)"

$(BUILD)/psl1ght_mapped_lwmutex: tests/optional/psl1ght_mapped_lwmutex.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-mapped-lwmutex
test-public-psl1ght-mapped-lwmutex: $(BUILD)/psl1ght_mapped_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_mapped_lwmutex "$(PSL1GHT_ELF)"

$(BUILD)/ppu_mcrf_tests: tests/ppu_mcrf_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-mcrf
test-ppu-mcrf: $(BUILD)/ppu_mcrf_tests
	$(BUILD)/ppu_mcrf_tests
test: test-ppu-mcrf

.PHONY: test-public-psl1ght-mcrf
test-public-psl1ght-mcrf: $(BUILD)/psl1ght_mapped_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_mapped_lwmutex "$(PSL1GHT_ELF)" --advance-mcrf

$(BUILD)/psl1ght_rsxtimestamp_ramfs: tests/optional/psl1ght_rsxtimestamp_ramfs.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtimestamp-ramfs
test-public-psl1ght-rsxtimestamp-ramfs: $(BUILD)/psl1ght_rsxtimestamp_ramfs
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_rsxtimestamp_ramfs "$(PSL1GHT_ELF)"

$(BUILD)/rsxtimestamp_ramfs_tests: tests/rsxtimestamp_ramfs_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-rsxtimestamp-ramfs
test-rsxtimestamp-ramfs: $(BUILD)/rsxtimestamp_ramfs_tests
	$(BUILD)/rsxtimestamp_ramfs_tests
test: test-rsxtimestamp-ramfs

$(BUILD)/psl1ght_rsxtimestamp_chmod: tests/optional/psl1ght_rsxtimestamp_chmod.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtimestamp-chmod
test-public-psl1ght-rsxtimestamp-chmod: $(BUILD)/psl1ght_rsxtimestamp_chmod
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_rsxtimestamp_chmod "$(PSL1GHT_ELF)"

$(BUILD)/rsxtimestamp_chmod_tests: tests/rsxtimestamp_chmod_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-rsxtimestamp-chmod
test-rsxtimestamp-chmod: $(BUILD)/rsxtimestamp_chmod_tests
	$(BUILD)/rsxtimestamp_chmod_tests
test: test-rsxtimestamp-chmod

$(BUILD)/psl1ght_mapped_lwmutex_lock: tests/optional/psl1ght_mapped_lwmutex_lock.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-mapped-lwmutex-lock
test-public-psl1ght-mapped-lwmutex-lock: $(BUILD)/psl1ght_mapped_lwmutex_lock
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_mapped_lwmutex_lock "$(PSL1GHT_ELF)"

$(BUILD)/psl1ght_initial_tls_lwmutex: tests/optional/psl1ght_initial_tls_lwmutex.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-initial-tls-lwmutex
test-public-psl1ght-initial-tls-lwmutex: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)"
.PHONY: test-public-semaphore-detached-final test-lv2-semaphore-detached-final test-public-semaphore-poster-overflow
test: test-lv2-semaphore-detached-final
$(BUILD)/inspect_public_semaphore_detached_final: tools/inspect_public_semaphore_detached_final.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-semaphore-detached-final: $(APP) $(BUILD)/inspect_public_semaphore_detached_final
	$(PYTHON) -B tools/verify_public_semaphore_detached_final.py $(APP) $(BUILD)/inspect_public_semaphore_detached_final "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"
$(BUILD)/lv2_semaphore_detached_final_tests: tests/lv2_semaphore_detached_final_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lv2-semaphore-detached-final: $(APP) $(BUILD)/lv2_semaphore_detached_final_tests
	$(PYTHON) -B tests/test_lv2_semaphore_detached_final.py $(APP) $(BUILD)/lv2_semaphore_detached_final_tests
$(BUILD)/inspect_public_semaphore_poster_overflow: tools/inspect_public_semaphore_poster_overflow.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-lv2-semaphore-poster-overflow
test: test-lv2-semaphore-poster-overflow
test-lv2-semaphore-poster-overflow: $(APP)
	$(PYTHON) -B tests/test_lv2_semaphore_poster_overflow.py $(APP)
test-public-semaphore-poster-overflow: $(APP) $(BUILD)/inspect_public_semaphore_poster_overflow
	$(PYTHON) -B tools/verify_public_semaphore_poster_overflow.py $(APP) $(BUILD)/inspect_public_semaphore_poster_overflow "$(SEMAPHORE_ELF)" "$(SEMAPHORE_EXPECTED)"


.PHONY: test-spu-mpyhhau-075
test: test-spu-mpyhhau-075
test-spu-mpyhhau-075: $(BUILD)/spu_mpyhhau_075
	$(BUILD)/spu_mpyhhau_075
$(BUILD)/spu_mpyhhau_075: tests/spu_mpyhhau_075.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_mpyhhau_075: tools/inspect_public_spu_mpyhhau_075.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@



.PHONY: test-spu-ahi-076
test: test-spu-ahi-076
test-spu-ahi-076: $(BUILD)/spu_ahi_076
	$(BUILD)/spu_ahi_076
$(BUILD)/spu_ahi_076: tests/spu_ahi_076.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_public_spu_ahi_076: tools/inspect_public_spu_ahi_076.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@


.PHONY: test-spu-bare-decimal-077
test: test-spu-bare-decimal-077
test-spu-bare-decimal-077: $(BUILD)/spu_printf_event_053
	$(BUILD)/spu_printf_event_053 --bare-decimal-077

$(BUILD)/inspect_public_spu_bare_decimal_077: tools/inspect_public_spu_bare_decimal_077.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-sfhi-078
test: test-spu-sfhi-078
test-spu-sfhi-078: $(BUILD)/spu_sfhi_078
	$(BUILD)/spu_sfhi_078
$(BUILD)/spu_sfhi_078: tests/spu_sfhi_078.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_sfhi_078: tools/inspect_public_spu_sfhi_078.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-orx-079
test: test-spu-orx-079
test-spu-orx-079: $(BUILD)/spu_orx_079
	$(BUILD)/spu_orx_079
$(BUILD)/spu_orx_079: tests/spu_orx_079.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_orx_079: tools/inspect_public_spu_orx_079.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-nand-080
test: test-spu-nand-080
test-spu-nand-080: $(BUILD)/spu_nand_080
	$(BUILD)/spu_nand_080
$(BUILD)/spu_nand_080: tests/spu_nand_080.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_nand_080: tools/inspect_public_spu_nand_080.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-eqv-081
test: test-spu-eqv-081
test-spu-eqv-081: $(BUILD)/spu_eqv_081
	$(BUILD)/spu_eqv_081
$(BUILD)/spu_eqv_081: tests/spu_eqv_081.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_eqv_081: tools/inspect_public_spu_eqv_081.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-andhi-082
test: test-spu-andhi-082
test-spu-andhi-082: $(BUILD)/spu_andhi_082
	$(BUILD)/spu_andhi_082
$(BUILD)/spu_andhi_082: tests/spu_andhi_082.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_andhi_082: tools/inspect_public_spu_andhi_082.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-orhi-083
test: test-spu-orhi-083
test-spu-orhi-083: $(BUILD)/spu_orhi_083
	$(BUILD)/spu_orhi_083
$(BUILD)/spu_orhi_083: tests/spu_orhi_083.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_orhi_083: tools/inspect_public_spu_orhi_083.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-public-psl1ght-second-initial-tls-lwmutex
test-public-psl1ght-second-initial-tls-lwmutex: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --second

.PHONY: test-public-psl1ght-third-initial-tls-lwmutex
test-public-psl1ght-third-initial-tls-lwmutex: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --third

.PHONY: test-public-psl1ght-mapped-recursive-lwmutex-lock
test-public-psl1ght-mapped-recursive-lwmutex-lock: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --recursive

.PHONY: test-public-psl1ght-mapped-recursive-lwmutex-unlock
test-public-psl1ght-mapped-recursive-lwmutex-unlock: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --recursive-unlock

.PHONY: test-public-psl1ght-rsxtimestamp-fstat
test-public-psl1ght-rsxtimestamp-fstat: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --fstat

.PHONY: test-public-psl1ght-rsxtimestamp-lseek
test-public-psl1ght-rsxtimestamp-lseek: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --lseek

.PHONY: test-public-psl1ght-mapped-final-lwmutex-unlock
test-public-psl1ght-mapped-final-lwmutex-unlock: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --final-unlock

.PHONY: test-public-psl1ght-second-initial-tls-lwmutex-lock
test-public-psl1ght-second-initial-tls-lwmutex-lock: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --tls-second-lock

.PHONY: test-public-psl1ght-rsxtimestamp-stdout-fstat-error
test-public-psl1ght-rsxtimestamp-stdout-fstat-error: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --stdout-fstat-error

$(BUILD)/ppu_lwax_tests: tests/ppu_lwax_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-lwax
test-ppu-lwax: $(BUILD)/ppu_lwax_tests
	$(BUILD)/ppu_lwax_tests
test: test-ppu-lwax

.PHONY: test-public-psl1ght-rsxtimestamp-lwax
test-public-psl1ght-rsxtimestamp-lwax: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --lwax

.PHONY: test-public-psl1ght-owned-initial-tls-lwmutex-operations
test-public-psl1ght-owned-initial-tls-lwmutex-operations: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --tls-owned-operations

.PHONY: test-public-psl1ght-rsxtimestamp-mapped-tty
test-public-psl1ght-rsxtimestamp-mapped-tty: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --mapped-tty

.PHONY: test-public-psl1ght-rsxtimestamp-mapped-ramfs
test-public-psl1ght-rsxtimestamp-mapped-ramfs: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --mapped-ramfs

.PHONY: test-public-psl1ght-rsxtimestamp-disconnected-pad
test-public-psl1ght-rsxtimestamp-disconnected-pad: $(BUILD)/psl1ght_initial_tls_lwmutex
	@test -n "$(PSL1GHT_ELF)" || (echo "set PSL1GHT_ELF to the separately supplied pinned open rsxtimestamp ELF" >&2; exit 1)
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --pad-init

.PHONY: test-public-psl1ght-rsxtimestamp-extended-mmapper
test-public-psl1ght-rsxtimestamp-extended-mmapper: $(BUILD)/psl1ght_initial_tls_lwmutex
	@test -n "$(PSL1GHT_ELF)" || (echo "set PSL1GHT_ELF to the separately supplied pinned open rsxtimestamp ELF" >&2; exit 1)
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --extended-mmapper

.PHONY: test-public-psl1ght-rsxtimestamp-second-map
test-public-psl1ght-rsxtimestamp-second-map: $(BUILD)/psl1ght_initial_tls_lwmutex
	@test -n "$(PSL1GHT_ELF)" || (echo "set PSL1GHT_ELF to the separately supplied pinned open rsxtimestamp ELF" >&2; exit 1)
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --second-map

.PHONY: test-public-psl1ght-rsxtimestamp-gcm-mmapper
test-public-psl1ght-rsxtimestamp-gcm-mmapper: $(BUILD)/psl1ght_initial_tls_lwmutex
	@test -n "$(PSL1GHT_ELF)" || (echo "set PSL1GHT_ELF to the separately supplied pinned open rsxtimestamp ELF" >&2; exit 1)
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --gcm-mmapper

.PHONY: test-public-psl1ght-rsxtimestamp-gcm-label
test-public-psl1ght-rsxtimestamp-gcm-label: $(BUILD)/psl1ght_initial_tls_lwmutex
	@test -n "$(PSL1GHT_ELF)" || (echo "set PSL1GHT_ELF to the separately supplied pinned open rsxtimestamp ELF" >&2; exit 1)
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --gcm-label

.PHONY: test-public-psl1ght-rsxtimestamp-gcm-graphics
test-public-psl1ght-rsxtimestamp-gcm-graphics: $(BUILD)/psl1ght_initial_tls_lwmutex
	@test -n "$(PSL1GHT_ELF)" || (echo "set PSL1GHT_ELF to the separately supplied pinned open rsxtimestamp ELF" >&2; exit 1)
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --gcm-graphics

.PHONY: test-public-psl1ght-rsxtimestamp-pad-info
test-public-psl1ght-rsxtimestamp-pad-info: $(BUILD)/psl1ght_initial_tls_lwmutex
	@test -n "$(PSL1GHT_ELF)" || (echo "set PSL1GHT_ELF to the separately supplied pinned open rsxtimestamp ELF" >&2; exit 1)
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --pad-info

.PHONY: test-public-psl1ght-rsxtimestamp-sdk-flip
test-public-psl1ght-rsxtimestamp-sdk-flip: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --sdk-flip

# Owned first-frame XRGB state/depth-only probe. Does not execute a color
# clear: raw X storage rule remains uncalibrated. No external images needed.
.PHONY: test-xrgb-clear-probe
test: test-xrgb-clear-probe
$(BUILD)/xrgb_clear_probe_tests: tests/xrgb_clear_probe_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
XRGB_PROBE_MODES = descriptor depth depth-masked f3 f3-after-depth f3-after-descriptor rgb-partial alpha-only bad-inactive-offset bad-inactive-pitch argb-disabled bad-format bad-dma overlap bad-align bad-extent bad-color-mask bad-scissor bad-clear-mask bad-depth-mask bad-tail report-first
XRGB_PROBE_FIXTURES = $(addprefix $(BUILD)/xrgb-probe-,$(addsuffix .elf,$(XRGB_PROBE_MODES)))
$(BUILD)/xrgb-probe-%.elf: tools/make_xrgb_clear_probe_fixture.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) -B $< $@ --mode $*
test-xrgb-clear-probe: $(BUILD)/xrgb_clear_probe_tests $(XRGB_PROBE_FIXTURES)
	$(BUILD)/xrgb_clear_probe_tests $(XRGB_PROBE_FIXTURES)

# Explicit owned first-pair report model: logical event ticks only, no
# physical timer or color-clear/flip execution. No external files required.
.PHONY: test-local-report-model
test: test-local-report-model
$(BUILD)/local_report_model_tests: tests/local_report_model_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
LOCAL_REPORT_MODES = begin pair split split-end f3 split-f3 tail clear-tail end-first end-without-clear duplicate-begin duplicate-end second-clear clear-before-begin other-mask bad-type bad-type2 bad-index misaligned-offset big-offset bad-count nonincrement truncated counter-enable query-dma tamper-driver tamper-sentinel tamper-prior late-repeat
LOCAL_REPORT_FIXTURES = $(addprefix $(BUILD)/local-report-,$(addsuffix .elf,$(LOCAL_REPORT_MODES)))
$(BUILD)/local-report-%.elf: tools/make_local_report_model_fixture.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) -B $< $@ --mode $*
test-local-report-model: $(BUILD)/local_report_model_tests $(LOCAL_REPORT_FIXTURES)
	$(BUILD)/local_report_model_tests $(LOCAL_REPORT_FIXTURES)

# Owned preserve-X RGB model, explicit only. Actual words remain distinct
# from original runtime publication; backend label and flip unsupported.
.PHONY: test-xrgb-preserve-storage-model
$(BUILD)/xrgb_preserve_storage_model_tests: tests/xrgb_preserve_storage_model_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
XRGB_PRESERVE_MODES = small-pair small-split small-clear-split small-bad-tail small-after-tail small-bad-mask small-bad-scissor small-bad-zmask small-bad-alias small-after-nop small-raw-read full-pair full-backend-refusal
XRGB_PRESERVE_FIXTURES = $(addprefix $(BUILD)/xrgb-preserve-,$(addsuffix .elf,$(XRGB_PRESERVE_MODES)))
$(BUILD)/xrgb-preserve-%.elf: tools/make_xrgb_preserve_storage_fixture.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) -B $< $@ --mode $*
test-xrgb-preserve-storage-model: $(BUILD)/xrgb_preserve_storage_model_tests $(XRGB_PRESERVE_FIXTURES)
	$(BUILD)/xrgb_preserve_storage_model_tests $(XRGB_PRESERVE_FIXTURES)

.PHONY: test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-model
test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-model: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --sdk-flip-xrgb-model

# Explicit host-owned no-draw backend-label effect, never presentation.
.PHONY: test-xrgb-backend-label-model
$(BUILD)/xrgb_backend_label_model_tests: tests/xrgb_backend_label_model_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/backend-label-fixtures/complete.stamp: tools/make_backend_label_model_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) -B $< $(BUILD)/backend-label-fixtures
test-xrgb-backend-label-model: $(BUILD)/xrgb_backend_label_model_tests $(BUILD)/backend-label-fixtures/complete.stamp
	$(BUILD)/xrgb_backend_label_model_tests $(BUILD)/backend-label-fixtures

.PHONY: test-public-psl1ght-rsxtimestamp-sdk-flip-backend-model
test-public-psl1ght-rsxtimestamp-sdk-flip-backend-model: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --sdk-flip-backend-model

$(BUILD)/xrgb_headless_readback_tests: tests/xrgb_headless_readback_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/readback-fixtures/complete.stamp: tools/make_xrgb_headless_readback_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) -B $< $(BUILD)/readback-fixtures
test-xrgb-headless-readback: $(BUILD)/xrgb_headless_readback_tests $(BUILD)/readback-fixtures/complete.stamp
	$(BUILD)/xrgb_headless_readback_tests $(BUILD)/readback-fixtures

.PHONY: test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-readback
test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-readback: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --sdk-flip-xrgb-readback

# Owned model regressions run without the separately supplied public ELF.
.PHONY: test-xrgb-headless-readback
test: test-xrgb-preserve-storage-model test-xrgb-backend-label-model test-xrgb-headless-readback

.PHONY: test-xrgb-wait-flip-enqueue
$(BUILD)/xrgb_wait_flip_enqueue_tests: tests/xrgb_wait_flip_enqueue_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/wait-flip-fixtures/complete.stamp: tools/make_xrgb_wait_flip_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) $< $(BUILD)/wait-flip-fixtures
test-xrgb-wait-flip-enqueue: $(BUILD)/xrgb_wait_flip_enqueue_tests $(BUILD)/wait-flip-fixtures/complete.stamp
	$(BUILD)/xrgb_wait_flip_enqueue_tests $(BUILD)/wait-flip-fixtures

.PHONY: test-xrgb-poll-sleep
$(BUILD)/xrgb_poll_sleep_tests: tests/xrgb_poll_sleep_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/poll-sleep-fixtures/complete.stamp: tools/make_xrgb_poll_sleep_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) $< $(BUILD)/poll-sleep-fixtures
test-xrgb-poll-sleep: $(BUILD)/xrgb_poll_sleep_tests $(BUILD)/poll-sleep-fixtures/complete.stamp
	$(BUILD)/xrgb_poll_sleep_tests $(BUILD)/poll-sleep-fixtures

.PHONY: test-xrgb-completion-model
$(BUILD)/xrgb_completion_model_tests: tests/xrgb_completion_model_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/completion-fixtures/complete.stamp: tools/make_xrgb_completion_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) $< $(BUILD)/completion-fixtures
test-xrgb-completion-model: $(BUILD)/xrgb_completion_model_tests $(BUILD)/completion-fixtures/complete.stamp
	$(BUILD)/xrgb_completion_model_tests $(BUILD)/completion-fixtures

.PHONY: test-xrgb-logical-timestamp
$(BUILD)/xrgb_logical_timestamp_tests: tests/xrgb_logical_timestamp_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/logical-timestamp-fixtures/complete.stamp: tools/make_xrgb_logical_timestamp_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) $< $(BUILD)/logical-timestamp-fixtures
test-xrgb-logical-timestamp: $(BUILD)/xrgb_logical_timestamp_tests $(BUILD)/logical-timestamp-fixtures/complete.stamp
	$(BUILD)/xrgb_logical_timestamp_tests $(BUILD)/logical-timestamp-fixtures

.PHONY: test-xrgb-sequential-frames
$(BUILD)/xrgb_sequential_frames_tests: tests/xrgb_sequential_frames_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/sequential-frames-fixtures/complete.stamp: tools/make_xrgb_two_frame_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) $< $(BUILD)/sequential-frames-fixtures
test-xrgb-sequential-frames: $(BUILD)/xrgb_sequential_frames_tests $(BUILD)/sequential-frames-fixtures/complete.stamp
	$(BUILD)/xrgb_sequential_frames_tests $(BUILD)/sequential-frames-fixtures

# Verified opt-in lifecycle tests run under the normal developer suite; external ELF remains separate.
test: test-xrgb-wait-flip-enqueue test-xrgb-poll-sleep test-xrgb-completion-model test-xrgb-logical-timestamp test-xrgb-sequential-frames
.PHONY: test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-two-frame
test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-two-frame: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --sdk-flip-xrgb-two-frame

$(BUILD)/owned_triangle_bridge: tests/owned_triangle_bridge.cpp $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-owned-triangle-bridge
test-owned-triangle-bridge: $(BUILD)/owned_triangle_bridge
	for mode in triangles triangles-bad-edge triangles-bad-color triangles-bad-count triangles-bad-tail triangles-bad-shader; do $(PYTHON) tools/make_point_bridge_fixture.py $(BUILD)/$$mode.elf --mode $$mode; done
	$(BUILD)/owned_triangle_bridge $(BUILD)/triangles.elf $(BUILD)/triangles-bad-edge.elf $(BUILD)/triangles-bad-color.elf $(BUILD)/triangles-bad-count.elf $(BUILD)/triangles-bad-tail.elf $(BUILD)/triangles-bad-shader.elf $(BUILD)/owned-triangle-guest.ppm

.PHONY: test-xrgb-repeatable-frames
$(BUILD)/xrgb_repeatable_frames_tests: tests/xrgb_repeatable_frames_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/repeatable-frames-fixtures/complete.stamp: tools/make_xrgb_repeatable_fixtures.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	$(PYTHON) $< $(BUILD)/repeatable-frames-fixtures
test-xrgb-repeatable-frames: $(BUILD)/xrgb_repeatable_frames_tests $(BUILD)/repeatable-frames-fixtures/complete.stamp
	$(BUILD)/xrgb_repeatable_frames_tests $(BUILD)/repeatable-frames-fixtures

# Owned developer regressions; the public ELF replay remains an explicit separate target.
test: test-xrgb-repeatable-frames test-owned-triangle-bridge
.PHONY: test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-repeatable
test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-repeatable: $(BUILD)/psl1ght_initial_tls_lwmutex
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4"' "$(PSL1GHT_ELF)"
	$(BUILD)/psl1ght_initial_tls_lwmutex "$(PSL1GHT_ELF)" --sdk-flip-xrgb-repeatable

$(BUILD)/owned_texture_bridge: tests/owned_texture_bridge.cpp $(OBJ) src/rsx_point_renderer.cpp vp-mov-reference/vp.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-owned-texture-bridge
test-owned-texture-bridge: $(BUILD)/owned_texture_bridge
	for mode in texture texture-bad-format texture-bad-control texture-bad-alias texture-bad-shader texture-bad-tie texture-bad-second-uv texture-bad-tail; do $(PYTHON) tools/make_point_bridge_fixture.py $(BUILD)/$$mode.elf --mode $$mode; done
	$(BUILD)/owned_texture_bridge $(BUILD)/texture.elf $(BUILD)/texture-bad-format.elf $(BUILD)/texture-bad-control.elf $(BUILD)/texture-bad-alias.elf $(BUILD)/texture-bad-shader.elf $(BUILD)/texture-bad-tie.elf $(BUILD)/texture-bad-second-uv.elf $(BUILD)/texture-bad-tail.elf $(BUILD)/owned-texture-guest.ppm

# Explicit owned texture regressions run with the developer suite.
test: test-owned-texture-bridge

$(BUILD)/inspect_psl1ght_spurs_startup: tools/inspect_psl1ght_spurs_startup.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/psl1ght_process32: tests/optional/psl1ght_process32.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spurs-process32
test-public-psl1ght-spurs-process32: $(BUILD)/psl1ght_process32
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	$(BUILD)/psl1ght_process32 "$(SPURS_ELF)"

$(BUILD)/psl1ght_spurs_resource_limits: tests/optional/psl1ght_spurs_resource_limits.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spurs-resource-limits
test-public-psl1ght-spurs-resource-limits: $(BUILD)/psl1ght_spurs_resource_limits
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	$(BUILD)/psl1ght_spurs_resource_limits "$(SPURS_ELF)"

$(BUILD)/psl1ght_rsxtest_large_mapper: tests/optional/psl1ght_rsxtest_large_mapper.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-large-mapper
test-public-psl1ght-rsxtest-large-mapper: $(BUILD)/psl1ght_rsxtest_large_mapper
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_large_mapper "$(RSXTEST_ELF)"

$(BUILD)/psl1ght_rsxtest_tls_ro: tests/optional/psl1ght_rsxtest_tls_ro.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-tls-ro
test-public-psl1ght-rsxtest-tls-ro: $(BUILD)/psl1ght_rsxtest_tls_ro
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_tls_ro "$(RSXTEST_ELF)"

$(BUILD)/psl1ght_rsxtest_fstat_stack: tests/optional/psl1ght_rsxtest_fstat_stack.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-fstat-stack
test-public-psl1ght-rsxtest-fstat-stack: $(BUILD)/psl1ght_rsxtest_fstat_stack
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_fstat_stack "$(RSXTEST_ELF)"

# External original sample remains checksum-pinned and separate from the developer suite.
.PHONY: test-public-psl1ght-spurs-shared-startup
test-public-psl1ght-spurs-shared-startup: $(BUILD)/inspect_psl1ght_spurs_startup
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	@out=$$($(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" 2>&1); rc=$$?; printf '%s\n' "$$out"; test "$$rc" -eq 1 && printf '%s\n' "$$out" | grep -Fx 'loader failure: unsupported CELL_LV2 primary process parameters'
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-tls-ro
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-fstat
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-lbzx
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-priority
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-attribute
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-prefix
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-instance-review

$(BUILD)/ppu_lbzx_tests: tests/ppu_lbzx_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-lbzx
test-ppu-lbzx: $(BUILD)/ppu_lbzx_tests
	$(BUILD)/ppu_lbzx_tests
test: test-ppu-lbzx

$(BUILD)/psl1ght_rsxtest_gcm_io: tests/optional/psl1ght_rsxtest_gcm_io.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-gcm-io
test-public-psl1ght-rsxtest-gcm-io: $(BUILD)/psl1ght_rsxtest_gcm_io
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_gcm_io "$(RSXTEST_ELF)"

$(BUILD)/psl1ght_rsxtest_video_availability: tests/optional/psl1ght_rsxtest_video_availability.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-video-availability
test-public-psl1ght-rsxtest-video-availability: $(BUILD)/psl1ght_rsxtest_video_availability
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_video_availability "$(RSXTEST_ELF)" "$(BUILD)/rsxtest-first-fifo.bin"

$(BUILD)/psl1ght_main_priority: tests/optional/psl1ght_main_priority.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-main-priority
test-public-psl1ght-main-priority: $(BUILD)/psl1ght_main_priority
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	$(BUILD)/psl1ght_main_priority "$(SPURS_ELF)"

$(BUILD)/psl1ght_spurs_attribute: tests/optional/psl1ght_spurs_attribute.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spurs-attribute
test-public-psl1ght-spurs-attribute: $(BUILD)/psl1ght_spurs_attribute
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	$(BUILD)/psl1ght_spurs_attribute "$(SPURS_ELF)"

$(BUILD)/psl1ght_spurs_prefix: tests/optional/psl1ght_spurs_prefix.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spurs-prefix
test-public-psl1ght-spurs-prefix: $(BUILD)/psl1ght_spurs_prefix
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	$(BUILD)/psl1ght_spurs_prefix "$(SPURS_ELF)"

$(BUILD)/psl1ght_rsxtest_idle_barrier: tests/optional/psl1ght_rsxtest_idle_barrier.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-idle-barrier
test-public-psl1ght-rsxtest-idle-barrier: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)"

$(BUILD)/ppu_fmadd_tests: tests/ppu_fmadd_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-fmadd
test-ppu-fmadd: $(BUILD)/ppu_fmadd_tests
	$(PYTHON) tests/test_ppu_fmadd_oracle.py $(BUILD)/ppu_fmadd_tests
test: test-ppu-fmadd

.PHONY: test-public-psl1ght-rsxtest-fmadd
test-public-psl1ght-rsxtest-fmadd: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --fmadd

.PHONY: test-ppu-fmadds
test-ppu-fmadds: $(BUILD)/ppu_fmadd_tests
	$(PYTHON) tests/test_ppu_fmadds_oracle.py $(BUILD)/ppu_fmadd_tests
test: test-ppu-fmadds

$(BUILD)/ppu_vrsqrte_model_tests: tests/ppu_vrsqrte_model_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-vrsqrte-model
test-ppu-vrsqrte-model: $(BUILD)/ppu_vrsqrte_model_tests
	$(PYTHON) tests/test_ppu_vrsqrte_model_oracle.py $(BUILD)/ppu_vrsqrte_model_tests
test: test-ppu-vrsqrte-model

# Original lawful external sputhread remains checksum-pinned and separate from the developer suite.
$(BUILD)/inspect_sputhread: tools/inspect_sputhread.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_image_owned_tests: tests/optional/spu_image_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-image
test-public-psl1ght-spu-image: $(BUILD)/inspect_sputhread $(BUILD)/spu_image_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_image_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread "$(SPUTHREAD_ELF)" --spu-limits strict
	$(BUILD)/inspect_sputhread "$(SPUTHREAD_ELF)" --spu-limits image

.PHONY: test-public-psl1ght-rsxtest-fmadds
test-public-psl1ght-rsxtest-fmadds: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --fmadds

.PHONY: test-public-psl1ght-rsxtest-rsqrt-analytical
test-public-psl1ght-rsxtest-rsqrt-analytical: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --rsqrt-analytical

$(BUILD)/inspect_sputhread_group: tools/inspect_sputhread_group.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_group_owned_tests: tests/optional/spu_group_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-empty-group
test-public-psl1ght-spu-empty-group: $(BUILD)/inspect_sputhread_group $(BUILD)/spu_group_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_group_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_group "$(SPUTHREAD_ELF)" --spu-limits strict
	$(BUILD)/inspect_sputhread_group "$(SPUTHREAD_ELF)" --spu-limits image
	$(BUILD)/inspect_sputhread_group "$(SPUTHREAD_ELF)" --spu-limits group

$(BUILD)/ppu_mfocrf_model_tests: tests/ppu_mfocrf_model_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-mfocrf-model
test-ppu-mfocrf-model: $(BUILD)/ppu_mfocrf_model_tests
	$(BUILD)/ppu_mfocrf_model_tests
test: test-ppu-mfocrf-model

.PHONY: test-public-psl1ght-rsxtest-mfocrf-defined-mask
test-public-psl1ght-rsxtest-mfocrf-defined-mask: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --mfocrf-defined-mask

$(BUILD)/spu_image_quota_tests: tests/optional/spu_image_quota_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-image-quota
test-public-psl1ght-spu-image-quota: $(BUILD)/spu_image_quota_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_image_quota_tests "$(SPUTHREAD_ELF)"

$(BUILD)/inspect_sputhread_queue: tools/inspect_sputhread_queue.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_queue_owned_tests: tests/optional/spu_queue_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-empty-event-queue
test-public-psl1ght-spu-empty-event-queue: $(BUILD)/inspect_sputhread_queue $(BUILD)/spu_queue_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_queue_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_queue "$(SPUTHREAD_ELF)" --spu-limits strict
	$(BUILD)/inspect_sputhread_queue "$(SPUTHREAD_ELF)" --spu-limits image
	$(BUILD)/inspect_sputhread_queue "$(SPUTHREAD_ELF)" --spu-limits group
	$(BUILD)/inspect_sputhread_queue "$(SPUTHREAD_ELF)" --spu-limits queue

$(BUILD)/inspect_sputhread_thread: tools/inspect_sputhread_thread.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_thread_owned_tests: tests/optional/spu_thread_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-dormant-thread
test-public-psl1ght-spu-dormant-thread: $(BUILD)/inspect_sputhread_thread $(BUILD)/spu_thread_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_thread_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_thread "$(SPUTHREAD_ELF)" --spu-limits strict
	$(BUILD)/inspect_sputhread_thread "$(SPUTHREAD_ELF)" --spu-limits image
	$(BUILD)/inspect_sputhread_thread "$(SPUTHREAD_ELF)" --spu-limits group
	$(BUILD)/inspect_sputhread_thread "$(SPUTHREAD_ELF)" --spu-limits queue
	$(BUILD)/inspect_sputhread_thread "$(SPUTHREAD_ELF)" --spu-limits thread

$(BUILD)/ppu_cror_tests: tests/ppu_cror_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-cror
test-ppu-cror: $(BUILD)/ppu_cror_tests
	$(BUILD)/ppu_cror_tests
test: test-ppu-cror

$(BUILD)/ppu_vrefp_model_tests: tests/ppu_vrefp_model_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-ppu-vrefp-model
test-ppu-vrefp-model: $(BUILD)/ppu_vrefp_model_tests
	$(PYTHON) tests/test_ppu_vrefp_model_oracle.py $(BUILD)/ppu_vrefp_model_tests
test: test-ppu-vrefp-model

$(BUILD)/inspect_sputhread_config: tools/inspect_sputhread_config.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_config_owned_tests: tests/optional/spu_config_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-signal-config
test-public-psl1ght-spu-signal-config: $(BUILD)/inspect_sputhread_config $(BUILD)/spu_config_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_config_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_config "$(SPUTHREAD_ELF)" --spu-limits strict
	$(BUILD)/inspect_sputhread_config "$(SPUTHREAD_ELF)" --spu-limits image
	$(BUILD)/inspect_sputhread_config "$(SPUTHREAD_ELF)" --spu-limits group
	$(BUILD)/inspect_sputhread_config "$(SPUTHREAD_ELF)" --spu-limits queue
	$(BUILD)/inspect_sputhread_config "$(SPUTHREAD_ELF)" --spu-limits thread
	$(BUILD)/inspect_sputhread_config "$(SPUTHREAD_ELF)" --spu-limits config

$(BUILD)/inspect_sputhread_connection: tools/inspect_sputhread_connection.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_connection_owned_tests: tests/optional/spu_connection_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-user-event-attachment
test-public-psl1ght-spu-user-event-attachment: $(BUILD)/inspect_sputhread_connection $(BUILD)/spu_connection_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_connection_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_connection "$(SPUTHREAD_ELF)" --spu-limits strict
	$(BUILD)/inspect_sputhread_connection "$(SPUTHREAD_ELF)" --spu-limits image
	$(BUILD)/inspect_sputhread_connection "$(SPUTHREAD_ELF)" --spu-limits group
	$(BUILD)/inspect_sputhread_connection "$(SPUTHREAD_ELF)" --spu-limits queue
	$(BUILD)/inspect_sputhread_connection "$(SPUTHREAD_ELF)" --spu-limits thread
	$(BUILD)/inspect_sputhread_connection "$(SPUTHREAD_ELF)" --spu-limits config
	$(BUILD)/inspect_sputhread_connection "$(SPUTHREAD_ELF)" --spu-limits-fstat connection

.PHONY: test-public-psl1ght-rsxtest-cror
test-public-psl1ght-rsxtest-cror: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --cror

.PHONY: test-public-psl1ght-rsxtest-pad-info
test-public-psl1ght-rsxtest-pad-info: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --pad-info

.PHONY: test-public-psl1ght-rsxtest-vrefp-analytical
test-public-psl1ght-rsxtest-vrefp-analytical: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --vrefp-analytical

$(BUILD)/rsxtest_shade_metadata: tests/optional/rsxtest_shade_metadata.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_sputhread_rotmai: tools/inspect_sputhread_rotmai.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_start_owned_tests: tests/optional/spu_start_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_rotmai_owned_tests: tests/spu_rotmai_owned_tests.cpp $(BUILD)/memory.o $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-spu-rotmai
test-spu-rotmai: $(BUILD)/spu_rotmai_owned_tests
	$(BUILD)/spu_rotmai_owned_tests
test: test-spu-rotmai
.PHONY: test-public-psl1ght-spu-group-start
test-public-psl1ght-spu-group-start: $(BUILD)/inspect_sputhread_rotmai $(BUILD)/spu_start_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_start_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_rotmai "$(SPUTHREAD_ELF)" --spu-limits-fstat start

$(BUILD)/inspect_sputhread_snr: tools/inspect_sputhread_snr.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_snr_lv2_tests: tests/optional/spu_snr_lv2_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_snr_channel_tests: tests/spu_snr_channel_tests.cpp $(BUILD)/memory.o $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-spu-snr-channels
test-spu-snr-channels: $(BUILD)/spu_snr_channel_tests
	$(BUILD)/spu_snr_channel_tests
test: test-spu-snr-channels
.PHONY: test-public-psl1ght-spu-signal-wait
test-public-psl1ght-spu-signal-wait: $(BUILD)/inspect_sputhread_snr $(BUILD)/spu_snr_lv2_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_snr_lv2_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_snr "$(SPUTHREAD_ELF)" --spu-limits-fstat start
	$(BUILD)/inspect_sputhread_snr "$(SPUTHREAD_ELF)" --spu-limits-fstat signal

.PHONY: test-public-psl1ght-rsxtest-lbzx-replay
test-public-psl1ght-rsxtest-lbzx-replay: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --lbzx-replay

.PHONY: test-public-psl1ght-rsxtest-shade-metadata
test-public-psl1ght-rsxtest-shade-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier $(BUILD)/rsxtest_shade_metadata
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/rsxtest_shade_metadata "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --shade-metadata

$(BUILD)/rsxtest_front_face_metadata: tests/optional/rsxtest_front_face_metadata.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/spu_clgtbi_xsbh_tests: tests/spu_clgtbi_xsbh_tests.cpp $(BUILD)/memory.o $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-spu-clgtbi-xsbh
test-spu-clgtbi-xsbh: $(BUILD)/spu_clgtbi_xsbh_tests
	$(BUILD)/spu_clgtbi_xsbh_tests
test: test-spu-clgtbi-xsbh

$(BUILD)/spu_brhnz_tests: tests/spu_brhnz_tests.cpp $(BUILD)/memory.o $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-spu-brhnz
test-spu-brhnz: $(BUILD)/spu_brhnz_tests
	$(BUILD)/spu_brhnz_tests
test: test-spu-brhnz

$(BUILD)/inspect_sputhread_mailbox: tools/inspect_sputhread_mailbox.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_mailbox_owned_tests: tests/optional/spu_mailbox_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-user-event-mailbox
test-public-psl1ght-spu-user-event-mailbox: $(BUILD)/inspect_sputhread_mailbox $(BUILD)/spu_mailbox_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_mailbox_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_mailbox "$(SPUTHREAD_ELF)" --spu-limits-fstat signal
	$(BUILD)/inspect_sputhread_mailbox "$(SPUTHREAD_ELF)" --spu-limits-fstat mailbox

$(BUILD)/inspect_sputhread_exit: tools/inspect_sputhread_exit.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_exit_owned_tests: tests/optional/spu_exit_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-thread-exit
test-public-psl1ght-spu-thread-exit: $(BUILD)/inspect_sputhread_exit $(BUILD)/spu_exit_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_exit_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_exit "$(SPUTHREAD_ELF)" --spu-limits-fstat signal
	$(BUILD)/inspect_sputhread_exit "$(SPUTHREAD_ELF)" --spu-limits-fstat mailbox
	$(BUILD)/inspect_sputhread_exit "$(SPUTHREAD_ELF)" --spu-limits-fstat exit

.PHONY: test-public-psl1ght-rsxtest-front-face-metadata
test-public-psl1ght-rsxtest-front-face-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier $(BUILD)/rsxtest_front_face_metadata
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/rsxtest_front_face_metadata "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --front-face-metadata

$(BUILD)/rsxtest_xrgb_descriptor_metadata: tests/optional/rsxtest_xrgb_descriptor_metadata.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_sputhread_receive: tools/inspect_sputhread_receive.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) -o $@
$(BUILD)/spu_receive_owned_tests: tests/optional/spu_receive_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) -o $@
.PHONY: test-public-psl1ght-spu-ppu-fifo-receive
test-public-psl1ght-spu-ppu-fifo-receive: $(BUILD)/inspect_sputhread_receive $(BUILD)/spu_receive_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_receive_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_receive "$(SPUTHREAD_ELF)" --spu-limits-fstat exit
	$(BUILD)/inspect_sputhread_receive "$(SPUTHREAD_ELF)" --spu-limits-fstat receive

.PHONY: test-public-psl1ght-rsxtest-xrgb-descriptor-metadata
test-public-psl1ght-rsxtest-xrgb-descriptor-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier $(BUILD)/rsxtest_xrgb_descriptor_metadata
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/rsxtest_xrgb_descriptor_metadata "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --xrgb-descriptor-metadata

$(BUILD)/rsxtest_texture_cache_metadata: tests/optional/rsxtest_texture_cache_metadata.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_sputhread_join: tools/inspect_sputhread_join.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_join_owned_tests: tests/optional/spu_join_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-completed-join
test-public-psl1ght-spu-completed-join: $(BUILD)/inspect_sputhread_join $(BUILD)/spu_join_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_join_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_join "$(SPUTHREAD_ELF)" --spu-limits-fstat receive
	$(BUILD)/inspect_sputhread_join "$(SPUTHREAD_ELF)" --spu-limits-fstat join

$(BUILD)/inspect_sputhread_cleanup: tools/inspect_sputhread_cleanup.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_cleanup_owned_tests: tests/optional/spu_cleanup_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-joined-cleanup
test-public-psl1ght-spu-joined-cleanup: $(BUILD)/inspect_sputhread_cleanup $(BUILD)/spu_cleanup_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_cleanup_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_cleanup "$(SPUTHREAD_ELF)" --spu-limits-fstat join
	$(BUILD)/inspect_sputhread_cleanup "$(SPUTHREAD_ELF)" --spu-limits-fstat cleanup

.PHONY: test-public-psl1ght-rsxtest-texture-cache-metadata
test-public-psl1ght-rsxtest-texture-cache-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier $(BUILD)/rsxtest_texture_cache_metadata
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/rsxtest_texture_cache_metadata "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --texture-cache-metadata

$(BUILD)/inspect_sputhread_mapper: tools/inspect_sputhread_mapper.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/mapper_owned_tests: tests/optional/mapper_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-original-exit
test-public-psl1ght-spu-original-exit: $(BUILD)/inspect_sputhread_mapper $(BUILD)/mapper_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/mapper_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_sputhread_mapper "$(SPUTHREAD_ELF)" --spu-limits-fstat cleanup
	$(BUILD)/inspect_sputhread_mapper "$(SPUTHREAD_ELF)" --spu-limits-fstat teardown

$(BUILD)/rsxtest_texture_descriptor_metadata: tests/optional/rsxtest_texture_descriptor_metadata.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-public-psl1ght-rsxtest-texture-descriptor-metadata
test-public-psl1ght-rsxtest-texture-descriptor-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier $(BUILD)/rsxtest_texture_descriptor_metadata
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/rsxtest_texture_descriptor_metadata "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --texture-descriptor-metadata

$(BUILD)/inspect_sputhread_args_on: tools/inspect_sputhread_args_on.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_arguments_owned_tests: tests/optional/spu_arguments_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-group-arguments
test-public-psl1ght-spu-group-arguments: $(BUILD)/inspect_sputhread_args_on $(BUILD)/inspect_sputhread_mapper $(BUILD)/spu_arguments_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243","09cab4042728728f17eb481b10c1fdd22c4594d697f7230b4981306f4d209d18","af5a8b38d14915294d79afe8c978acc2e3226faf19c8acb799bee93f22a8ec79"]' "$(SPUTHREAD_ELF)" "$(SPU_CAPTURE_BIN)" "$(SPU_SCALAR_BIN)"
	$(BUILD)/spu_arguments_owned_tests "$(SPUTHREAD_ELF)" "$(SPU_CAPTURE_BIN)" "$(SPU_SCALAR_BIN)"
	$(BUILD)/inspect_sputhread_mapper "$(SPUTHREAD_ELF)" --spu-limits-fstat teardown
	$(BUILD)/inspect_sputhread_args_on "$(SPUTHREAD_ELF)" --spu-limits-fstat teardown

$(BUILD)/dec_reference_tests: tests/optional/dec_reference_tests.cpp $(BUILD)/memory.o $(BUILD)/spu.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-owned-spu-decrementer-reference
test-owned-spu-decrementer-reference: $(BUILD)/dec_reference_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="f69f725321139e812af5b3503972b1e54307088f74b6b9958f05f9027f9cc7cb"' "$(DEC_REFERENCE_BIN)"
	$(BUILD)/dec_reference_tests "$(DEC_REFERENCE_BIN)"

# Standalone explicit mathematical shader diagnostics; no live renderer use.
RSX_SHADER_DIAGNOSTIC_SRC := tests/optional/rsxtest_shader_models
$(BUILD)/rsxtest_mesh_witness: $(RSX_SHADER_DIAGNOSTIC_SRC)/mesh_observer.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/rsxtest_vp_models: $(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_exact.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_rounded.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/vp/driver.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_exact.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(filter %.cpp,$^) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/rsxtest_fp_models: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/fp_prefix.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/round_math.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/divsq_math.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/cc_math.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/transcendental_math.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/ieee_underflow.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/texture_math.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/rsxtest_trans_reference: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/trans_driver.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/transcendental_math.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/round_math.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/rsxtest_cc_reference: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/cc_driver.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/cc_math.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/rsxtest_divsq_reference: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/divsq_driver.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/divsq_math.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/round_math.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/rsxtest_tiny_reference: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/tiny_driver.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/ieee_underflow.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/transcendental_math.hpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/round_math.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/rsxtest_texture_reference: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/texture_driver.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/texture_math.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-shader-models
test-public-psl1ght-rsxtest-shader-models: $(BUILD)/rsxtest_mesh_witness $(BUILD)/rsxtest_vp_models $(BUILD)/rsxtest_fp_models $(BUILD)/rsxtest_texture_reference $(BUILD)/rsxtest_tiny_reference $(BUILD)/rsxtest_trans_reference $(BUILD)/rsxtest_cc_reference $(BUILD)/rsxtest_divsq_reference
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b","ec0ea02770114abbc5e32c2334ae49375116faf7bbfbbc6be39a38e01a9be368"]' "$(RSXTEST_ELF)" "$(RSXTEST_FPO)"
	mkdir -p "$(BUILD)/rsxtest-shader-witness/mesh" "$(BUILD)/rsxtest-shader-witness/vp" "$(BUILD)/rsxtest-shader-witness/fp" "$(BUILD)/rsxtest-shader-witness/texture"
	cd "$(BUILD)/rsxtest-shader-witness/mesh" && "$(abspath $(BUILD)/rsxtest_mesh_witness)" "$(abspath $(RSXTEST_ELF))" --lbzx-replay > actual.log
	cd "$(BUILD)/rsxtest-shader-witness/mesh" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/extract_fifo.py)" actual.log actual-second-fifo.bin
	cd "$(BUILD)/rsxtest-shader-witness/mesh" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/extract_texture.py)"
	cd "$(BUILD)/rsxtest-shader-witness/vp" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/vp/oracle.py)" ../mesh/actual-second-fifo.bin ../mesh "$(abspath $(BUILD)/rsxtest_vp_models)"
	cd "$(BUILD)/rsxtest-shader-witness/texture" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/texture_oracle.py)" ../mesh/texture-guest.bin ../vp/separate-actual-vertex-model.bin ../mesh/actual-second-fifo.bin "$(abspath $(BUILD)/rsxtest_texture_reference)"
	cd "$(BUILD)/rsxtest-shader-witness/fp" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/divsq_oracle.py)" "$(abspath $(BUILD)/rsxtest_divsq_reference)"
	cd "$(BUILD)/rsxtest-shader-witness/fp" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/trans_oracle.py)" "$(abspath $(BUILD)/rsxtest_trans_reference)"
	cd "$(BUILD)/rsxtest-shader-witness/fp" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/cc_oracle.py)" "$(abspath $(BUILD)/rsxtest_cc_reference)"
	cd "$(BUILD)/rsxtest-shader-witness/fp" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/tiny_oracle.py)" "$(abspath $(BUILD)/rsxtest_tiny_reference)"
	cd "$(BUILD)/rsxtest-shader-witness/fp" && $(PYTHON) -B "$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/oracle.py)" ../mesh/actual-second-fifo.bin "$(abspath $(RSXTEST_FPO))" ../vp/separate-actual-vertex-model.bin ../mesh/texture-guest.bin "$(abspath $(BUILD)/rsxtest_fp_models)"

$(BUILD)/generic_xrgb_clear_tests: tests/generic_xrgb_clear_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
GENERIC_XRGB_CLEAR_MODES := good bad-tail bad-color bad-stencil bad-depth bad-scissor alpha-only draw-tail overlap overrun bad-format prior-commit
GENERIC_XRGB_CLEAR_FIXTURES := $(addprefix $(BUILD)/generic-xrgb-fixtures/,$(addsuffix .elf,$(GENERIC_XRGB_CLEAR_MODES)))
$(BUILD)/generic-xrgb-fixtures/%.elf: tools/make_generic_xrgb_clear_fixture.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	mkdir -p $(@D)
	$(PYTHON) -B $< $@ --mode $*
.PHONY: test-generic-xrgb-clear
test-generic-xrgb-clear: $(BUILD)/generic_xrgb_clear_tests $(GENERIC_XRGB_CLEAR_FIXTURES)
	$(BUILD)/generic_xrgb_clear_tests $(BUILD)/generic-xrgb-fixtures $(BUILD)/owned-clear
test: test-generic-xrgb-clear

.PHONY: test-public-psl1ght-rsxtest-generic-xrgb-clear
test-public-psl1ght-rsxtest-generic-xrgb-clear: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --generic-xrgb-clear

$(BUILD)/tb_reference_tests: tests/optional/tb_reference_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-owned-ppu-timebase-reference
test-owned-ppu-timebase-reference: $(BUILD)/tb_reference_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="49d0961305708aba4e2520c17e01e93208d3714e493d00f698e29933a01c0f7e"' "$(TB_REFERENCE_BIN)"
	$(BUILD)/tb_reference_tests "$(TB_REFERENCE_BIN)"

$(BUILD)/rsxtest_depth_viewport_metadata: tests/optional/rsxtest_depth_viewport_metadata.cpp tests/optional/psl1ght_rsxtest_idle_barrier.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/inspect_sputhread_shared_dec: tools/inspect_sputhread_shared_dec.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/shared_dec_owned_tests: tests/optional/shared_dec_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spu-shared-dec
test-public-psl1ght-spu-shared-dec: $(BUILD)/inspect_sputhread_shared_dec $(BUILD)/shared_dec_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243","a4ca8b0169cbbfa4013410d417df5948b040133fb1ee7bbe1933e886c0c9ebbf","d6fe09c6e60d829307ca6c2b9ce099672ed66523ad26677085a3c23dd5dd22b6"]' "$(SPUTHREAD_ELF)" "$(SHARED_DEC_SPU_BIN)" "$(SHARED_DEC_PPU_BIN)"
	$(BUILD)/shared_dec_owned_tests "$(SPUTHREAD_ELF)" "$(SHARED_DEC_SPU_BIN)" "$(SHARED_DEC_PPU_BIN)"
	$(BUILD)/inspect_sputhread_shared_dec "$(SPUTHREAD_ELF)" --spu-limits-fstat teardown
	$(BUILD)/inspect_sputhread_shared_dec "$(SPUTHREAD_ELF)" --spu-limits-fstat teardown-sync-zero
	$(BUILD)/inspect_sputhread_shared_dec "$(SPUTHREAD_ELF)" --spu-limits-fstat teardown-sync-option

.PHONY: test-public-psl1ght-rsxtest-depth-viewport-metadata
test-public-psl1ght-rsxtest-depth-viewport-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier $(BUILD)/rsxtest_depth_viewport_metadata
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/rsxtest_depth_viewport_metadata "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --depth-control-metadata
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --viewport-clip-metadata

$(BUILD)/inspect_spuparallel: tools/inspect_spuparallel.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spuparallel_mapped_output_tests: tests/optional/spuparallel_mapped_output_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-mapped-output
test-public-psl1ght-spuparallel-mapped-output: $(BUILD)/inspect_spuparallel $(BUILD)/spuparallel_mapped_output_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spuparallel_mapped_output_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel "$(SPUPARALLEL_ELF)" --spu-limits-fstat join
	$(BUILD)/inspect_spuparallel "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown

$(BUILD)/inline_literal_transfer_tests: tests/inline_literal_transfer_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
INLINE_LITERAL_MODES := valid1 valid2 valid3 valid4 bad-dma bad-align bad-point bad-size bad-format bad-pitch bad-padding bad-count bad-header instruction-target outside-program outside-local flow bad-op bad-src no-end overlap late-tail no-bind bad-bind strict-binding overlap-surface late-overlap overlap-texture two-programs prior-commit draw-tail truncate too-many too-long
INLINE_LITERAL_FIXTURES := $(addprefix $(BUILD)/inline-literal-fixtures/,$(addsuffix .elf,$(INLINE_LITERAL_MODES)))
$(BUILD)/inline-literal-fixtures/%.elf: tools/make_inline_literal_fixture.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	mkdir -p $(@D)
	$(PYTHON) -B $< $@ --mode $*
.PHONY: test-inline-literal-transfer
test-inline-literal-transfer: $(BUILD)/inline_literal_transfer_tests $(INLINE_LITERAL_FIXTURES)
	$(BUILD)/inline_literal_transfer_tests $(BUILD)/inline-literal-fixtures $(BUILD)/owned-inline

test: test-inline-literal-transfer

$(BUILD)/rotqmbyi_reference_tests: tests/optional/rotqmbyi_reference_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-spu-rotqmbyi
test-spu-rotqmbyi: $(BUILD)/rotqmbyi_reference_tests
	$(BUILD)/rotqmbyi_reference_tests
test: test-spu-rotqmbyi

$(BUILD)/inspect_spuparallel_rotqmbyi: tools/inspect_spuparallel_rotqmbyi.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-rotqmbyi
test-public-psl1ght-spuparallel-rotqmbyi: $(BUILD)/inspect_spuparallel_rotqmbyi
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_rotqmbyi "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown

$(BUILD)/inspect_spuparallel_dma_setup: tools/inspect_spuparallel_dma_setup.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_dma_setup_tests: tests/optional/spu_dma_setup_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-dma-setup
test-public-psl1ght-spuparallel-dma-setup: $(BUILD)/inspect_spuparallel_dma_setup $(BUILD)/spu_dma_setup_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_dma_setup_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_dma_setup "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-setup

.PHONY: test-public-psl1ght-rsxtest-inline-literal-transfer
test-public-psl1ght-rsxtest-inline-literal-transfer: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --inline-literal-transfer

# Explicit, standalone mathematical raster reference only. GMP is required
# solely for this optional diagnostic, not Cellseed or default QA.
RSX_IDEAL_RASTER_SRC := $(RSX_SHADER_DIAGNOSTIC_SRC)/raster
RSX_IDEAL_RASTER_BUILD := $(BUILD)/rsxtest-ideal-raster
$(RSX_IDEAL_RASTER_BUILD)/fp_engine.generated.hpp: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/fp_prefix.cpp $(RSX_IDEAL_RASTER_SRC)/prepare_engine.py
	mkdir -p $(@D)
	$(PYTHON) -B $(RSX_IDEAL_RASTER_SRC)/prepare_engine.py $< $@
$(RSX_IDEAL_RASTER_BUILD)/raster: $(RSX_IDEAL_RASTER_SRC)/raster.cpp
	mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $< $(LDFLAGS) -lgmpxx -lgmp -o $@
$(RSX_IDEAL_RASTER_BUILD)/shade: $(RSX_IDEAL_RASTER_SRC)/shade.cpp $(RSX_IDEAL_RASTER_BUILD)/fp_engine.generated.hpp $(wildcard $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/*.hpp)
	$(CXX) $(CXXFLAGS) -I$(RSX_IDEAL_RASTER_BUILD) -I$(RSX_SHADER_DIAGNOSTIC_SRC)/fp $< $(LDFLAGS) -o $@
.PHONY: test-public-psl1ght-rsxtest-ideal-raster
test-public-psl1ght-rsxtest-ideal-raster: test-public-psl1ght-rsxtest-shader-models $(RSX_IDEAL_RASTER_BUILD)/raster $(RSX_IDEAL_RASTER_BUILD)/shade
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["d79743792392d685af5f751fa021b81f95f5d28d09cb6bb966b9abdcbc6e348f","e4c4ee5213ef3c8f3179a241baaf15bdfce5d055da5ae7dbbb39db80f5779d00"]' "$(RSXTEST_MAIN_CPP)" "$(RSXTEST_NV40_H)"
	$(PYTHON) -B $(RSX_IDEAL_RASTER_SRC)/state_audit.py $(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin "$(RSXTEST_MAIN_CPP)" "$(RSXTEST_NV40_H)"
	cp $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/fraction_ref.py $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/divsq_oracle.py $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/trans_oracle.py $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/tiny_oracle.py $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/texture_oracle.py $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/oracle.py $(BUILD)/rsxtest-shader-witness/fp/
	cd $(RSX_IDEAL_RASTER_BUILD) && set -e; for model in separate fused; do \
	  ./raster ../rsxtest-shader-witness/vp/$$model-actual-vertex-model.bin ../rsxtest-shader-witness/mesh/sphere-indices.bin ../rsxtest-shader-witness/mesh/donut-indices.bin $$model; \
	  ./shade $$model.inputs.bin ../rsxtest-shader-witness/fp/sphere-fp.bin ../rsxtest-shader-witness/fp/donut-fp.bin ../rsxtest-shader-witness/mesh/texture-guest.bin $$model-shaded $$model; \
	  $(PYTHON) -B "$(abspath $(RSX_IDEAL_RASTER_SRC)/raster_oracle.py)" ../rsxtest-shader-witness/vp/$$model-actual-vertex-model.bin ../rsxtest-shader-witness/mesh/sphere-indices.bin ../rsxtest-shader-witness/mesh/donut-indices.bin $$model; \
	  $(PYTHON) -B "$(abspath $(RSX_IDEAL_RASTER_SRC)/color_oracle.py)" ../rsxtest-shader-witness/fp ../rsxtest-shader-witness/mesh/texture-guest.bin $$model $$model-shaded $$model; \
	done
	cd $(RSX_IDEAL_RASTER_BUILD) && $(PYTHON) -B "$(abspath $(RSX_IDEAL_RASTER_SRC)/compare_models.py)"

$(BUILD)/inspect_spuparallel_dma_get: tools/inspect_spuparallel_dma_get.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_dma_get_tests: tests/optional/spu_dma_get_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-dma-get
test-public-psl1ght-spuparallel-dma-get: $(BUILD)/inspect_spuparallel_dma_get $(BUILD)/spu_dma_get_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_dma_get_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_dma_get "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-setup
	$(BUILD)/inspect_spuparallel_dma_get "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-get

# Explicit owned local64 FP binding metadata, no shader execution.
$(BUILD)/fp_bind64_metadata_tests: tests/fp_bind64_metadata_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) -o $@
FP_BIND64_MODES := valid zero-coords centroid max-temps bad-dma bad-alignment bad-high flow bad-op bad-src half-dst half-temp precision bad-nodst reserved-input no-end missing-coord duplicate-coord unused-coord bad-coord bad-count bad-control few-temps many-temps missing-control coord-before control-before second-bind late-tail draw-tail overlap-surface late-overlap prior-commit transfer-valid transfer-late-tail transfer-bad-control
FP_BIND64_FIXTURES := $(addprefix $(BUILD)/fp-bind64-fixtures/,$(addsuffix .elf,$(FP_BIND64_MODES)))
$(BUILD)/fp-bind64-fixtures/%.elf: tools/make_fp_bind64_fixture.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	mkdir -p $(@D)
	python3 tools/make_fp_bind64_fixture.py $@ --mode $*
.PHONY: test-fp-bind64-metadata
test-fp-bind64-metadata: $(BUILD)/fp_bind64_metadata_tests $(FP_BIND64_FIXTURES)
	$(BUILD)/fp_bind64_metadata_tests $(BUILD)/fp-bind64-fixtures

$(BUILD)/index_metadata_tests: tests/index_metadata_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
INDEX_METADATA_MODES=valid clip-all cache-ni draw-valid draw-split draw-three bad-clip bad-high-clip bad-cache bad-ni bad-index-dma bad-index-align bad-index-range duplicate-index bad-mask no-attribute bad-index bad-range-start bad-count bad-end truncated bad-topology late-tail prior-commit
INDEX_METADATA_FIXTURES=$(addprefix $(BUILD)/index-metadata-fixtures/,$(addsuffix .elf,$(INDEX_METADATA_MODES)))
$(BUILD)/index-metadata-fixtures/%.elf: tools/make_index_metadata_fixture.py tools/make_gcm_first_segment_fixture.py | $(BUILD)
	mkdir -p $(@D)
	python3 tools/make_index_metadata_fixture.py $@ --mode $*
.PHONY: test-index-metadata
test-index-metadata: $(BUILD)/index_metadata_tests $(INDEX_METADATA_FIXTURES)
	$(BUILD)/index_metadata_tests $(BUILD)/index-metadata-fixtures

test: test-fp-bind64-metadata test-index-metadata
.PHONY: test-public-psl1ght-rsxtest-fp-bind64-metadata test-public-psl1ght-rsxtest-indexed-metadata
test-public-psl1ght-rsxtest-fp-bind64-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --fragment-bind64-metadata
test-public-psl1ght-rsxtest-indexed-metadata: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --indexed-metadata

$(BUILD)/inspect_spuparallel_dma_tag: tools/inspect_spuparallel_dma_tag.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_dma_tag_tests: tests/optional/spu_dma_tag_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-dma-tag
test-public-psl1ght-spuparallel-dma-tag: $(BUILD)/inspect_spuparallel_dma_tag $(BUILD)/spu_dma_tag_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_dma_tag_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_dma_tag "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-get
	$(BUILD)/inspect_spuparallel_dma_tag "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-tag

$(BUILD)/inspect_spuparallel_dma_second: tools/inspect_spuparallel_dma_second.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_dma_second_tests: tests/optional/spu_dma_second_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-dma-second
test-public-psl1ght-spuparallel-dma-second: $(BUILD)/inspect_spuparallel_dma_tag $(BUILD)/inspect_spuparallel_dma_second $(BUILD)/spu_dma_second_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_dma_second_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_dma_tag "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-tag
	$(BUILD)/inspect_spuparallel_dma_second "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-second

# Optional pure in-memory ordered mathematical indexed draw and snapshot adapter.
# GMP is required only by these optional diagnostics, never the default core.
RSX_ORDERED_SRC := $(RSX_SHADER_DIAGNOSTIC_SRC)/ordered
RSX_ORDERED_BUILD := $(BUILD)/rsxtest-ordered-draw
RSX_ORDERED_VP_CPP := $(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_exact.cpp $(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_rounded.cpp
$(RSX_ORDERED_BUILD)/fp_engine.generated.hpp: $(RSX_SHADER_DIAGNOSTIC_SRC)/fp/fp_prefix.cpp $(RSX_IDEAL_RASTER_SRC)/prepare_engine.py
	mkdir -p $(@D)
	$(PYTHON) -B $(RSX_IDEAL_RASTER_SRC)/prepare_engine.py $< $@
$(RSX_ORDERED_BUILD)/test: $(RSX_ORDERED_SRC)/indexed_draw.cpp $(RSX_ORDERED_SRC)/test.cpp $(RSX_ORDERED_SRC)/indexed_draw.hpp $(RSX_ORDERED_SRC)/geometry.inc $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp $(RSX_ORDERED_VP_CPP)
	$(CXX) $(CXXFLAGS) -I$(RSX_ORDERED_BUILD) -I$(RSX_SHADER_DIAGNOSTIC_SRC)/vp -I$(RSX_SHADER_DIAGNOSTIC_SRC)/fp $(RSX_ORDERED_SRC)/indexed_draw.cpp $(RSX_ORDERED_SRC)/test.cpp $(RSX_ORDERED_VP_CPP) $(LDFLAGS) -lgmpxx -lgmp -o $@
$(RSX_ORDERED_BUILD)/snapshot_test: $(RSX_ORDERED_SRC)/indexed_draw.cpp $(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp $(RSX_ORDERED_SRC)/snapshot_test.cpp $(RSX_ORDERED_SRC)/indexed_draw.hpp $(RSX_ORDERED_SRC)/indexed_draw_snapshot.hpp $(RSX_ORDERED_SRC)/geometry.inc $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp $(RSX_ORDERED_VP_CPP)
	$(CXX) $(CXXFLAGS) -I$(RSX_ORDERED_BUILD) -I$(RSX_SHADER_DIAGNOSTIC_SRC)/vp -I$(RSX_SHADER_DIAGNOSTIC_SRC)/fp $(RSX_ORDERED_SRC)/indexed_draw.cpp $(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp $(RSX_ORDERED_SRC)/snapshot_test.cpp $(RSX_ORDERED_VP_CPP) $(LDFLAGS) -lgmpxx -lgmp -o $@
.PHONY: test-public-psl1ght-rsxtest-ordered-draw test-owned-rsxtest-ordered-draw-witness
test-public-psl1ght-rsxtest-ordered-draw: test-public-psl1ght-rsxtest-ideal-raster
	$(MAKE) test-owned-rsxtest-ordered-draw-witness
# Requires freshly regenerated and verified ideal-raster witnesses above.
test-owned-rsxtest-ordered-draw-witness: $(RSX_ORDERED_BUILD)/test $(RSX_ORDERED_BUILD)/snapshot_test
	cd $(RSX_ORDERED_BUILD) && set -e; for model in separate fused; do \
	  ./test ../rsxtest-shader-witness/mesh/actual-second-fifo.bin ../rsxtest-shader-witness/mesh ../rsxtest-shader-witness/vp/actual-vp.bin ../rsxtest-shader-witness/fp ../rsxtest-shader-witness/mesh/texture-guest.bin ../rsxtest-ideal-raster $$model $$model.probes; \
	  PYTHONPATH="$(abspath $(RSX_SHADER_DIAGNOSTIC_SRC)/fp)" $(PYTHON) -B "$(abspath $(RSX_ORDERED_SRC)/ordered_oracle.py)" ../rsxtest-shader-witness/vp/$$model-actual-vertex-model.bin ../rsxtest-shader-witness/mesh/sphere-indices.bin ../rsxtest-shader-witness/mesh/donut-indices.bin $$model.probes ../rsxtest-shader-witness/fp ../rsxtest-shader-witness/mesh/texture-guest.bin $$model; \
	done
	$(RSX_ORDERED_BUILD)/snapshot_test $(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin $(BUILD)/rsxtest-shader-witness/mesh $(BUILD)/rsxtest-shader-witness/vp/actual-vp.bin $(BUILD)/rsxtest-shader-witness/fp $(BUILD)/rsxtest-shader-witness/mesh/texture-guest.bin

# Explicit opt-in GMP mathematical reference bridge. The default C++ build
# does not depend on GMP, an external fixture, or these reference sources.
# Callers supply previously verified source-only reference directories and
# pinned private read-only open-homebrew witnesses; no ELF or raw is bundled.
INDEXED_MATH_REFERENCE_DIR ?=
INDEXED_VP_REFERENCE_DIR ?=
INDEXED_FP_REFERENCE_DIR ?=
INDEXED_FIFO_WITNESS ?=
INDEXED_VERTEX_WITNESS ?=
INDEXED_INDEX_WITNESS ?=
INDEXED_FRAGMENT_WITNESS ?=
INDEXED_TEXTURE_WITNESS ?=
INDEXED_OFFLINE_OWNER ?=
INDEXED_OFFLINE_RGB ?=
INDEXED_OFFLINE_DEPTH ?=
.PHONY: test-live-indexed-guest
test-live-indexed-guest: $(OBJ)
	@test -n "$(INDEXED_MATH_REFERENCE_DIR)" -a -n "$(INDEXED_VP_REFERENCE_DIR)" -a -n "$(INDEXED_FP_REFERENCE_DIR)"
	@test -n "$(INDEXED_FIFO_WITNESS)" -a -n "$(INDEXED_VERTEX_WITNESS)" -a -n "$(INDEXED_INDEX_WITNESS)" -a -n "$(INDEXED_FRAGMENT_WITNESS)" -a -n "$(INDEXED_TEXTURE_WITNESS)"
	@test -n "$(INDEXED_OFFLINE_OWNER)" -a -n "$(INDEXED_OFFLINE_RGB)" -a -n "$(INDEXED_OFFLINE_DEPTH)"
	printf '%s  %s\n' f51aa590c71ff061db5b2c30adef25ece921d5b80d4d9970c6373bab57e9faef "$(INDEXED_OFFLINE_OWNER)" b1cae71708d1a60d6f870ecfaa054869628105974fa054112a94fe00ecbbb8aa "$(INDEXED_OFFLINE_RGB)" 7fd5de99c0d38e4cf4af06231e241b201b6c63ec56dabc4115f7561f08a2f806 "$(INDEXED_OFFLINE_DEPTH)" | sha256sum -c -
	mkdir -p $(BUILD)/live-indexed-fixtures $(BUILD)/live-indexed-output
	for mode in valid late-tail missing-toggle; do python3 tools/make_live_indexed_fixture.py "$(BUILD)/live-indexed-fixtures/$$mode.elf" --mode $$mode --fifo "$(INDEXED_FIFO_WITNESS)" --vertices "$(INDEXED_VERTEX_WITNESS)" --indices "$(INDEXED_INDEX_WITNESS)" --fragment "$(INDEXED_FRAGMENT_WITNESS)" --texture "$(INDEXED_TEXTURE_WITNESS)"; done
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(INDEXED_MATH_REFERENCE_DIR)" -I"$(INDEXED_VP_REFERENCE_DIR)" -I"$(INDEXED_FP_REFERENCE_DIR)" tests/live_indexed_guest_tests.cpp "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw.cpp" "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw_snapshot.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_exact.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_rounded.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $(BUILD)/live_indexed_guest_tests
	$(BUILD)/live_indexed_guest_tests $(BUILD)/live-indexed-fixtures $(BUILD)/live-indexed-output "$(INDEXED_OFFLINE_OWNER)" "$(INDEXED_OFFLINE_RGB)" "$(INDEXED_OFFLINE_DEPTH)"

INDEXED_TORUS_VERTICES ?=
INDEXED_TORUS_INDICES ?=
INDEXED_SPHERE_FP ?=
INDEXED_TORUS_FP ?=
.PHONY: test-live-indexed-multi-guest
test-live-indexed-multi-guest: $(OBJ)
	@test -n "$(INDEXED_MATH_REFERENCE_DIR)" -a -n "$(INDEXED_VP_REFERENCE_DIR)" -a -n "$(INDEXED_FP_REFERENCE_DIR)"
	@test -n "$(INDEXED_FIFO_WITNESS)" -a -n "$(INDEXED_VERTEX_WITNESS)" -a -n "$(INDEXED_INDEX_WITNESS)" -a -n "$(INDEXED_FRAGMENT_WITNESS)" -a -n "$(INDEXED_TEXTURE_WITNESS)"
	@test -n "$(INDEXED_OFFLINE_OWNER)" -a -n "$(INDEXED_OFFLINE_RGB)" -a -n "$(INDEXED_OFFLINE_DEPTH)" -a -n "$(INDEXED_TORUS_VERTICES)" -a -n "$(INDEXED_TORUS_INDICES)" -a -n "$(INDEXED_SPHERE_FP)" -a -n "$(INDEXED_TORUS_FP)"
	printf '%s  %s\n' f51aa590c71ff061db5b2c30adef25ece921d5b80d4d9970c6373bab57e9faef "$(INDEXED_OFFLINE_OWNER)" b1cae71708d1a60d6f870ecfaa054869628105974fa054112a94fe00ecbbb8aa "$(INDEXED_OFFLINE_RGB)" 7fd5de99c0d38e4cf4af06231e241b201b6c63ec56dabc4115f7561f08a2f806 "$(INDEXED_OFFLINE_DEPTH)" 1716933593de23c305a04d27399ccf42c75f338add56bca91c7428fcf973d8c2 "$(INDEXED_SPHERE_FP)" 692e051ef3b6b3b4ec3737c56e64fa4946134078f51dfc7d9a16ebe239ece015 "$(INDEXED_TORUS_FP)" | sha256sum -c -
	mkdir -p $(BUILD)/live-indexed-multi-fixtures $(BUILD)/live-indexed-multi-output
	for mode in valid late-tail missing-toggle; do python3 tools/make_live_indexed_multi_fixture.py "$(BUILD)/live-indexed-multi-fixtures/$$mode.elf" --mode $$mode --fifo "$(INDEXED_FIFO_WITNESS)" --vertices "$(INDEXED_VERTEX_WITNESS)" --indices "$(INDEXED_INDEX_WITNESS)" --donut-vertices "$(INDEXED_TORUS_VERTICES)" --donut-indices "$(INDEXED_TORUS_INDICES)" --fragment "$(INDEXED_FRAGMENT_WITNESS)" --texture "$(INDEXED_TEXTURE_WITNESS)"; done
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(INDEXED_MATH_REFERENCE_DIR)" -I"$(INDEXED_VP_REFERENCE_DIR)" -I"$(INDEXED_FP_REFERENCE_DIR)" tests/live_indexed_multi_guest_tests.cpp "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw.cpp" "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw_snapshot.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_exact.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_rounded.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $(BUILD)/live_indexed_multi_guest_tests
	$(BUILD)/live_indexed_multi_guest_tests $(BUILD)/live-indexed-multi-fixtures $(BUILD)/live-indexed-multi-output "$(INDEXED_OFFLINE_OWNER)" "$(INDEXED_OFFLINE_RGB)" "$(INDEXED_OFFLINE_DEPTH)" "$(INDEXED_SPHERE_FP)" "$(INDEXED_TORUS_FP)"

INDEXED_FONT_FRAGMENT ?=
INDEXED_FONT_TEXTURE ?=
INDEXED_FONT_POSITION ?=
INDEXED_FONT_UV ?=
INDEXED_FONT_COLOR ?=
.PHONY: test-font-metadata
test-font-metadata: $(OBJ)
	@test -n "$(INDEXED_FIFO_WITNESS)" -a -n "$(INDEXED_VERTEX_WITNESS)" -a -n "$(INDEXED_INDEX_WITNESS)" -a -n "$(INDEXED_FRAGMENT_WITNESS)" -a -n "$(INDEXED_TEXTURE_WITNESS)" -a -n "$(INDEXED_TORUS_VERTICES)" -a -n "$(INDEXED_TORUS_INDICES)"
	@test -n "$(INDEXED_FONT_FRAGMENT)" -a -n "$(INDEXED_FONT_TEXTURE)" -a -n "$(INDEXED_FONT_POSITION)" -a -n "$(INDEXED_FONT_UV)" -a -n "$(INDEXED_FONT_COLOR)"
	mkdir -p $(BUILD)/font-metadata-fixtures
	for mode in valid bad-blend bad-equation bad-logic bad-depth bad-format bad-pitch bad-fp-control bad-color bad-count alias-vertex two-only; do python3 tools/make_font_metadata_fixture.py "$(BUILD)/font-metadata-fixtures/$$mode.elf" --mode $$mode --fifo "$(INDEXED_FIFO_WITNESS)" --vertices "$(INDEXED_VERTEX_WITNESS)" --indices "$(INDEXED_INDEX_WITNESS)" --donut-vertices "$(INDEXED_TORUS_VERTICES)" --donut-indices "$(INDEXED_TORUS_INDICES)" --fragment "$(INDEXED_FRAGMENT_WITNESS)" --texture "$(INDEXED_TEXTURE_WITNESS)" --font-fragment "$(INDEXED_FONT_FRAGMENT)" --font-texture "$(INDEXED_FONT_TEXTURE)" --font-position "$(INDEXED_FONT_POSITION)" --font-uv "$(INDEXED_FONT_UV)" --font-color "$(INDEXED_FONT_COLOR)"; done
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/font_metadata_tests.cpp $(OBJ) $(LDFLAGS) $(LDLIBS) -o $(BUILD)/font_metadata_tests
	$(BUILD)/font_metadata_tests $(BUILD)/font-metadata-fixtures

# Bounded DMA return and actual carry/borrow diagnostics; external open ELF only.
$(BUILD)/spu_dma_put_tests: tests/optional/spu_dma_put_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/cg_bg_reference_tests: tests/optional/cg_bg_reference_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_spuparallel_cg_bg: tools/inspect_spuparallel_cg_bg.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/sfx_experimental_taint_tests: tests/optional/sfx_experimental_taint_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_spuparallel_sfx_experimental: tools/inspect_spuparallel_sfx_experimental.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/spu_response_put_tests: tests/optional/spu_response_put_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_spuparallel_response_put: tools/inspect_spuparallel_response_put.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-dma-put-cgbg test-public-psl1ght-spuparallel-sfx-experimental test-public-psl1ght-spuparallel-response-put
test-public-psl1ght-spuparallel-dma-put-cgbg: $(BUILD)/inspect_spuparallel_dma_second $(BUILD)/spu_dma_put_tests $(BUILD)/cg_bg_reference_tests $(BUILD)/inspect_spuparallel_cg_bg
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_dma_put_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/cg_bg_reference_tests
	$(BUILD)/inspect_spuparallel_dma_second "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-second
	$(BUILD)/inspect_spuparallel_cg_bg "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-put

test-public-psl1ght-spuparallel-sfx-experimental: $(BUILD)/inspect_spuparallel_cg_bg $(BUILD)/sfx_experimental_taint_tests $(BUILD)/inspect_spuparallel_sfx_experimental
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/sfx_experimental_taint_tests
	$(BUILD)/inspect_spuparallel_cg_bg "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-put
	$(BUILD)/inspect_spuparallel_sfx_experimental "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-put-sfx-experimental

test-public-psl1ght-spuparallel-response-put: $(BUILD)/spu_response_put_tests $(BUILD)/inspect_spuparallel_sfx_experimental $(BUILD)/inspect_spuparallel_response_put
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_response_put_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_sfx_experimental "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-put-sfx-experimental
	$(BUILD)/inspect_spuparallel_response_put "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-response-put

# Reuse the canonical, regenerated reference compiler output in the opt-in live bridge.
.PHONY: test-public-psl1ght-rsxtest-live-indexed-sphere test-public-psl1ght-rsxtest-live-indexed-two
# Run after test-public-psl1ght-rsxtest-ideal-raster (which regenerates the verified open witness files).
test-public-psl1ght-rsxtest-live-indexed-sphere: $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp
	$(MAKE) test-live-indexed-guest INDEXED_MATH_REFERENCE_DIR="$(RSX_ORDERED_SRC)" INDEXED_VP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" INDEXED_FP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" CPPFLAGS="$(CPPFLAGS) -I$(RSX_ORDERED_BUILD)" $(RSX_LIVE_WITNESS_ARGS)
test-public-psl1ght-rsxtest-live-indexed-two: $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp
	$(MAKE) test-live-indexed-multi-guest INDEXED_MATH_REFERENCE_DIR="$(RSX_ORDERED_SRC)" INDEXED_VP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" INDEXED_FP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" CPPFLAGS="$(CPPFLAGS) -I$(RSX_ORDERED_BUILD)" $(RSX_LIVE_WITNESS_ARGS)
RSX_LIVE_WITNESS_ARGS = INDEXED_FIFO_WITNESS="$(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin" INDEXED_VERTEX_WITNESS="$(BUILD)/rsxtest-shader-witness/mesh/sphere-vertices.bin" INDEXED_INDEX_WITNESS="$(BUILD)/rsxtest-shader-witness/mesh/sphere-indices.bin" INDEXED_FRAGMENT_WITNESS="$(BUILD)/rsxtest-shader-witness/mesh/fragment-guest.bin" INDEXED_TEXTURE_WITNESS="$(BUILD)/rsxtest-shader-witness/mesh/texture-guest.bin" INDEXED_TORUS_VERTICES="$(BUILD)/rsxtest-shader-witness/mesh/donut-vertices.bin" INDEXED_TORUS_INDICES="$(BUILD)/rsxtest-shader-witness/mesh/donut-indices.bin" INDEXED_SPHERE_FP="$(BUILD)/rsxtest-shader-witness/fp/sphere-fp.bin" INDEXED_TORUS_FP="$(BUILD)/rsxtest-shader-witness/fp/donut-fp.bin" INDEXED_OFFLINE_OWNER="$(BUILD)/rsxtest-ideal-raster/separate.owner.bin" INDEXED_OFFLINE_RGB="$(BUILD)/rsxtest-ideal-raster/separate-shaded.rgb.bin" INDEXED_OFFLINE_DEPTH="$(BUILD)/rsxtest-ideal-raster/separate.depth.bin"

# Optional independent font and init-reference diagnostics. No external data is bundled.
RSX_FONT_SRC := $(RSX_SHADER_DIAGNOSTIC_SRC)/font
RSX_RESET_SRC := $(RSX_SHADER_DIAGNOSTIC_SRC)/reset
RSX_FONT_BUILD := $(BUILD)/rsxtest-font
FONT_WITNESS_DIR ?=
$(RSX_FONT_BUILD)/test: $(RSX_FONT_SRC)/font_draw.cpp $(RSX_FONT_SRC)/font_draw.hpp $(RSX_FONT_SRC)/test.cpp
	mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(RSX_FONT_SRC)/font_draw.cpp $(RSX_FONT_SRC)/test.cpp -lgmpxx -lgmp -o $@
.PHONY: test-public-psl1ght-rsxtest-font-metadata test-public-psl1ght-rsxtest-font-model test-public-psl1ght-rsxtest-reset-audit
# The external font witness comes from the included read-only observer on the unchanged open guest; hash check preflights every blob.
test-public-psl1ght-rsxtest-font-metadata:
	@test -n "$(FONT_WITNESS_DIR)"
	cd "$(FONT_WITNESS_DIR)" && sha256sum -c "$(abspath $(RSX_FONT_SRC)/WITNESS-SHA256.txt)"
	$(MAKE) test-font-metadata $(RSX_LIVE_WITNESS_ARGS) INDEXED_FONT_FRAGMENT="$(FONT_WITNESS_DIR)/font-fragment-guest.bin" INDEXED_FONT_TEXTURE="$(FONT_WITNESS_DIR)/font-texture-guest.bin" INDEXED_FONT_POSITION="$(FONT_WITNESS_DIR)/font-position-guest.bin" INDEXED_FONT_UV="$(FONT_WITNESS_DIR)/font-uv-guest.bin" INDEXED_FONT_COLOR="$(FONT_WITNESS_DIR)/font-color-guest.bin"

test-public-psl1ght-rsxtest-font-model: $(RSX_FONT_BUILD)/test
	@test -n "$(FONT_WITNESS_DIR)"
	cd "$(FONT_WITNESS_DIR)" && sha256sum -c "$(abspath $(RSX_FONT_SRC)/WITNESS-SHA256.txt)"
	$(RSX_FONT_BUILD)/test "$(FONT_WITNESS_DIR)" $(BUILD)/rsxtest-ideal-raster/separate-shaded.rgb.bin $(BUILD)/rsxtest-ideal-raster/separate.depth.bin $(RSX_FONT_BUILD)/ideal
	$(PYTHON) -B $(RSX_FONT_SRC)/oracle.py "$(FONT_WITNESS_DIR)" $(BUILD)/rsxtest-ideal-raster/separate-shaded.rgb.bin $(RSX_FONT_BUILD)/ideal

test-public-psl1ght-rsxtest-reset-audit:
	$(PYTHON) -B $(RSX_RESET_SRC)/audit.py $(BUILD)/rsxtest-first-fifo.bin $(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin
	$(PYTHON) -B $(RSX_RESET_SRC)/policy_demo.py

.PHONY: test-public-psl1ght-rsxtest-two-indexed-preflight test-public-psl1ght-rsxtest-font-preflight
test-public-psl1ght-rsxtest-two-indexed-preflight: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --two-indexed-preflight
test-public-psl1ght-rsxtest-font-preflight: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --font-metadata
$(RSX_FONT_BUILD)/observer: $(RSX_FONT_SRC)/observer.cpp $(OBJ) | $(BUILD)
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-rsxtest-font-witness
# Strict witness observer refuses the original second PUT. Run after regenerating the verified FIFO witness.
test-public-psl1ght-rsxtest-font-witness: $(RSX_FONT_BUILD)/observer
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	mkdir -p $(RSX_FONT_BUILD)/witness
	cd $(RSX_FONT_BUILD)/witness && ../observer "$(abspath $(RSXTEST_ELF))" --lbzx-replay > actual.log
	$(PYTHON) -B $(RSX_FONT_SRC)/extract_witness.py $(RSX_FONT_BUILD)/witness $(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin $(RSX_FONT_SRC)/WITNESS-SHA256.txt

# Bounded synchronous same-tag fenced sync publication, separate from the
# prior response-only and strict SFX profiles. Pinned open artifact external.
$(BUILD)/spu_sync_putf_tests: tests/optional/spu_sync_putf_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_spuparallel_sync_putf: tools/inspect_spuparallel_sync_putf.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-sync-putf
test-public-psl1ght-spuparallel-sync-putf: $(BUILD)/spu_sync_putf_tests $(BUILD)/inspect_spuparallel_sync_putf $(BUILD)/inspect_spuparallel_response_put $(BUILD)/inspect_spuparallel_cg_bg
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_sync_putf_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_cg_bg "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-put
	$(BUILD)/inspect_spuparallel_response_put "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-response-put
	$(BUILD)/inspect_spuparallel_sync_putf "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-sync-putf

# Opt-in dormant all-member event port metadata, pinned open sample harness.
.PHONY: test-public-psl1ght-spu-common-event-port
$(BUILD)/spu_common_port_owned_tests: tests/optional/spu_common_port_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-psl1ght-spu-common-event-port: $(BUILD)/spu_common_port_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_common_port_owned_tests "$(SPUTHREAD_ELF)"

.PHONY: test-reference-init-ideal-rne
test-reference-init-ideal-rne: $(OBJ)
	@test -n "$(INDEXED_MATH_REFERENCE_DIR)" -a -n "$(INDEXED_VP_REFERENCE_DIR)" -a -n "$(INDEXED_FP_REFERENCE_DIR)"
	@test -n "$(INDEXED_FIFO_WITNESS)" -a -n "$(INDEXED_VERTEX_WITNESS)" -a -n "$(INDEXED_INDEX_WITNESS)" -a -n "$(INDEXED_FRAGMENT_WITNESS)" -a -n "$(INDEXED_TEXTURE_WITNESS)"
	printf '%s  %s\n' f51aa590c71ff061db5b2c30adef25ece921d5b80d4d9970c6373bab57e9faef "$(INDEXED_OFFLINE_OWNER)" b1cae71708d1a60d6f870ecfaa054869628105974fa054112a94fe00ecbbb8aa "$(INDEXED_OFFLINE_RGB)" 7fd5de99c0d38e4cf4af06231e241b201b6c63ec56dabc4115f7561f08a2f806 "$(INDEXED_OFFLINE_DEPTH)" | sha256sum -c -
	mkdir -p $(BUILD)/reference-init-fixtures $(BUILD)/reference-init-output
	for mode in reference-valid reference-override reference-bad-dither reference-bad-mrt reference-late-tail; do python3 tools/make_live_indexed_fixture.py "$(BUILD)/reference-init-fixtures/$$mode.elf" --mode $$mode --fifo "$(INDEXED_FIFO_WITNESS)" --vertices "$(INDEXED_VERTEX_WITNESS)" --indices "$(INDEXED_INDEX_WITNESS)" --fragment "$(INDEXED_FRAGMENT_WITNESS)" --texture "$(INDEXED_TEXTURE_WITNESS)"; done
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(INDEXED_MATH_REFERENCE_DIR)" -I"$(INDEXED_VP_REFERENCE_DIR)" -I"$(INDEXED_FP_REFERENCE_DIR)" tests/live_indexed_guest_tests.cpp "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw.cpp" "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw_snapshot.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_exact.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_rounded.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $(BUILD)/reference_init_tests
	$(BUILD)/reference_init_tests $(BUILD)/reference-init-fixtures $(BUILD)/reference-init-output "$(INDEXED_OFFLINE_OWNER)" "$(INDEXED_OFFLINE_RGB)" "$(INDEXED_OFFLINE_DEPTH)" --reference-init

.PHONY: test-public-psl1ght-rsxtest-reference-init
test-public-psl1ght-rsxtest-reference-init: $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp
	$(MAKE) test-reference-init-ideal-rne INDEXED_MATH_REFERENCE_DIR="$(RSX_ORDERED_SRC)" INDEXED_VP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" INDEXED_FP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" CPPFLAGS="$(CPPFLAGS) -I$(RSX_ORDERED_BUILD)" $(RSX_LIVE_WITNESS_ARGS)

.PHONY: test-public-psl1ght-rsxtest-reference-init-preflight
test-public-psl1ght-rsxtest-reference-init-preflight: $(BUILD)/psl1ght_rsxtest_idle_barrier
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b"' "$(RSXTEST_ELF)"
	$(BUILD)/psl1ght_rsxtest_idle_barrier "$(RSXTEST_ELF)" --reference-init-font-preflight

# Explicit live, authored geometry + font transaction. Pinned open witnesses
# are supplied externally; no guest executable or output pixels are shipped.
INDEXED_FONT_EXPECTED_RGB ?=
.PHONY: test-live-indexed-font-guest test-public-psl1ght-rsxtest-live-indexed-font
test-live-indexed-font-guest: $(OBJ)
	@test -n "$(INDEXED_MATH_REFERENCE_DIR)" -a -n "$(INDEXED_VP_REFERENCE_DIR)" -a -n "$(INDEXED_FP_REFERENCE_DIR)"
	@test -n "$(FONT_WITNESS_DIR)" -a -n "$(INDEXED_FONT_EXPECTED_RGB)"
	cd "$(FONT_WITNESS_DIR)" && sha256sum -c "$(abspath $(RSX_FONT_SRC)/WITNESS-SHA256.txt)"
	printf '%s  %s\n' f51aa590c71ff061db5b2c30adef25ece921d5b80d4d9970c6373bab57e9faef "$(INDEXED_OFFLINE_OWNER)" b1cae71708d1a60d6f870ecfaa054869628105974fa054112a94fe00ecbbb8aa "$(INDEXED_OFFLINE_RGB)" 7fd5de99c0d38e4cf4af06231e241b201b6c63ec56dabc4115f7561f08a2f806 "$(INDEXED_OFFLINE_DEPTH)" 1716933593de23c305a04d27399ccf42c75f338add56bca91c7428fcf973d8c2 "$(INDEXED_SPHERE_FP)" 692e051ef3b6b3b4ec3737c56e64fa4946134078f51dfc7d9a16ebe239ece015 "$(INDEXED_TORUS_FP)" 488c99f6121c280e23b0977938b5d297850a808f633e4442130d571b14a130fb "$(INDEXED_FONT_EXPECTED_RGB)" | sha256sum -c -
	mkdir -p $(BUILD)/font-three-fixtures $(BUILD)/font-three-output
	for mode in valid late-tail tail-state between-clear bad-blend bad-count two-only late-input; do $(PYTHON) -B tools/make_font_metadata_fixture.py "$(BUILD)/font-three-fixtures/$$mode.elf" --mode $$mode --fifo "$(INDEXED_FIFO_WITNESS)" --vertices "$(INDEXED_VERTEX_WITNESS)" --indices "$(INDEXED_INDEX_WITNESS)" --donut-vertices "$(INDEXED_TORUS_VERTICES)" --donut-indices "$(INDEXED_TORUS_INDICES)" --fragment "$(INDEXED_FRAGMENT_WITNESS)" --texture "$(INDEXED_TEXTURE_WITNESS)" --font-fragment "$(FONT_WITNESS_DIR)/font-fragment-guest.bin" --font-texture "$(FONT_WITNESS_DIR)/font-texture-guest.bin" --font-position "$(FONT_WITNESS_DIR)/font-position-guest.bin" --font-uv "$(FONT_WITNESS_DIR)/font-uv-guest.bin" --font-color "$(FONT_WITNESS_DIR)/font-color-guest.bin"; done
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(INDEXED_MATH_REFERENCE_DIR)" -I"$(INDEXED_VP_REFERENCE_DIR)" -I"$(INDEXED_FP_REFERENCE_DIR)" -I"$(RSX_FONT_SRC)" tests/live_indexed_font_guest_tests.cpp "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw.cpp" "$(INDEXED_MATH_REFERENCE_DIR)/indexed_draw_snapshot.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_exact.cpp" "$(INDEXED_VP_REFERENCE_DIR)/rsxtest_diffuse_rounded.cpp" "$(RSX_FONT_SRC)/font_draw.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $(BUILD)/live_indexed_font_guest_tests
	$(BUILD)/live_indexed_font_guest_tests $(BUILD)/font-three-fixtures $(BUILD)/font-three-output "$(INDEXED_OFFLINE_OWNER)" "$(INDEXED_FONT_EXPECTED_RGB)" "$(INDEXED_OFFLINE_DEPTH)" "$(INDEXED_SPHERE_FP)" "$(INDEXED_TORUS_FP)"
	$(PYTHON) -B $(RSX_FONT_SRC)/oracle.py "$(FONT_WITNESS_DIR)" "$(INDEXED_OFFLINE_RGB)" "$(BUILD)/font-three-output/live-owned-three"
test-public-psl1ght-rsxtest-live-indexed-font: $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp
	$(MAKE) test-live-indexed-font-guest INDEXED_MATH_REFERENCE_DIR="$(RSX_ORDERED_SRC)" INDEXED_VP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" INDEXED_FP_REFERENCE_DIR="$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" CPPFLAGS="$(CPPFLAGS) -I$(RSX_ORDERED_BUILD)" $(RSX_LIVE_WITNESS_ARGS) FONT_WITNESS_DIR="$(FONT_WITNESS_DIR)" INDEXED_FONT_EXPECTED_RGB="$(INDEXED_FONT_EXPECTED_RGB)"

# Run after the live indexed+font target has built the test/witnesses.
.PHONY: test-public-psl1ght-rsxtest-reference-font
test-public-psl1ght-rsxtest-reference-font:
	@test -x "$(BUILD)/live_indexed_font_guest_tests" -a -n "$(FONT_WITNESS_DIR)" -a -n "$(INDEXED_FONT_EXPECTED_RGB)"
	$(MAKE) test-reference-font $(RSX_LIVE_WITNESS_ARGS) FONT_WITNESS_DIR="$(FONT_WITNESS_DIR)" INDEXED_FONT_EXPECTED_RGB="$(INDEXED_FONT_EXPECTED_RGB)"
.PHONY: test-reference-font
test-reference-font:
	mkdir -p $(BUILD)/reference-three-fixtures $(BUILD)/reference-three-output
	$(PYTHON) -B tools/make_font_metadata_fixture.py "$(BUILD)/reference-three-fixtures/reference-three.elf" --mode reference-three --fifo "$(INDEXED_FIFO_WITNESS)" --vertices "$(INDEXED_VERTEX_WITNESS)" --indices "$(INDEXED_INDEX_WITNESS)" --donut-vertices "$(INDEXED_TORUS_VERTICES)" --donut-indices "$(INDEXED_TORUS_INDICES)" --fragment "$(INDEXED_FRAGMENT_WITNESS)" --texture "$(INDEXED_TEXTURE_WITNESS)" --font-fragment "$(FONT_WITNESS_DIR)/font-fragment-guest.bin" --font-texture "$(FONT_WITNESS_DIR)/font-texture-guest.bin" --font-position "$(FONT_WITNESS_DIR)/font-position-guest.bin" --font-uv "$(FONT_WITNESS_DIR)/font-uv-guest.bin" --font-color "$(FONT_WITNESS_DIR)/font-color-guest.bin"
	$(BUILD)/live_indexed_font_guest_tests $(BUILD)/reference-three-fixtures $(BUILD)/reference-three-output "$(INDEXED_OFFLINE_OWNER)" "$(INDEXED_FONT_EXPECTED_RGB)" "$(INDEXED_OFFLINE_DEPTH)" "$(INDEXED_SPHERE_FP)" "$(INDEXED_TORUS_FP)" --reference-three
	cmp $(BUILD)/font-three-output/live-owned-three.rgb.bin $(BUILD)/reference-three-output/live-owned-three.rgb.bin
	cmp $(BUILD)/font-three-output/live-owned-three.z24s8.bin $(BUILD)/reference-three-output/live-owned-three.z24s8.bin
	cmp $(BUILD)/font-three-output/live-owned-three.probe.txt $(BUILD)/reference-three-output/live-owned-three.probe.txt
	$(PYTHON) -B $(RSX_FONT_SRC)/oracle.py "$(FONT_WITNESS_DIR)" "$(INDEXED_OFFLINE_RGB)" "$(BUILD)/reference-three-output/live-owned-three"

# Image backing retirement after actual completed joined one-shot group.
$(BUILD)/spu_joined_image_close_tests: tests/optional/spu_joined_image_close_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_spuparallel_image_close: tools/inspect_spuparallel_image_close.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-image-close
test-public-psl1ght-spuparallel-image-close: $(BUILD)/spu_joined_image_close_tests $(BUILD)/inspect_spuparallel_image_close $(BUILD)/inspect_spuparallel_sync_putf $(BUILD)/spu_cleanup_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert [hashlib.sha256(open(p,"rb").read()).hexdigest() for p in sys.argv[1:]]==["b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243","31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"]' "$(SPUTHREAD_ELF)" "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_cleanup_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/spu_joined_image_close_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_spuparallel_sync_putf "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-dma-sync-putf
	$(BUILD)/inspect_spuparallel_image_close "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-joined-image-close

# Unchanged open RSXTest second real PUT; explicit reference-init/ideal-RNE
# original guest buffer and synchronous ordered owned label, not a flip.
# Regenerate the existing pinned FIFO/font/ideal model witnesses first.
RSXTEST_SECOND_PUT_MODE ?=
.PHONY: test-public-psl1ght-rsxtest-original-second-put
test-public-psl1ght-rsxtest-original-second-put: $(OBJ) $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp
	@test -n "$(RSXTEST_ELF)" -a -n "$(FONT_WITNESS_DIR)" -a -n "$(INDEXED_FONT_EXPECTED_RGB)"
	cd "$(FONT_WITNESS_DIR)" && sha256sum -c "$(abspath $(RSX_FONT_SRC)/WITNESS-SHA256.txt)"
	printf '%s  %s\n' b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b "$(RSXTEST_ELF)" af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693 "$(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin" 488c99f6121c280e23b0977938b5d297850a808f633e4442130d571b14a130fb "$(INDEXED_FONT_EXPECTED_RGB)" 7fd5de99c0d38e4cf4af06231e241b201b6c63ec56dabc4115f7561f08a2f806 "$(BUILD)/rsxtest-ideal-raster/separate.depth.bin" 1716933593de23c305a04d27399ccf42c75f338add56bca91c7428fcf973d8c2 "$(BUILD)/rsxtest-shader-witness/fp/sphere-fp.bin" 692e051ef3b6b3b4ec3737c56e64fa4946134078f51dfc7d9a16ebe239ece015 "$(BUILD)/rsxtest-shader-witness/fp/donut-fp.bin" | sha256sum -c -
	mkdir -p $(BUILD)/original-second-put-output
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(RSX_ORDERED_BUILD)" -I"$(RSX_ORDERED_SRC)" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" -I"$(RSX_FONT_SRC)" tests/original_rsxtest_second_put_tests.cpp "$(RSX_ORDERED_SRC)/indexed_draw.cpp" "$(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp" "$(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_exact.cpp" "$(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_rounded.cpp" "$(RSX_FONT_SRC)/font_draw.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $(BUILD)/original-second-put-tests
	$(BUILD)/original-second-put-tests "$(RSXTEST_ELF)" "$(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin" "$(BUILD)/original-second-put-output" "$(INDEXED_FONT_EXPECTED_RGB)" "$(BUILD)/rsxtest-ideal-raster/separate.depth.bin" "$(BUILD)/rsxtest-shader-witness/fp/sphere-fp.bin" "$(BUILD)/rsxtest-shader-witness/fp/donut-fp.bin" $(RSXTEST_SECOND_PUT_MODE)
	@if [ -z "$(RSXTEST_SECOND_PUT_MODE)" ] || [ "$(RSXTEST_SECOND_PUT_MODE)" = valid ]; then $(PYTHON) -B $(RSX_FONT_SRC)/oracle.py "$(FONT_WITNESS_DIR)" "$(BUILD)/rsxtest-ideal-raster/separate-shaded.rgb.bin" "$(BUILD)/original-second-put-output/original-second-put"; fi

# Separate quiescent joined mapping teardown after real image close.
$(BUILD)/spu_joined_mapping_tests: tests/optional/spu_joined_mapping_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_spuparallel_joined_mapping: tools/inspect_spuparallel_joined_mapping.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-public-psl1ght-spuparallel-joined-mapping
test-public-psl1ght-spuparallel-joined-mapping: $(BUILD)/spu_joined_mapping_tests $(BUILD)/inspect_spuparallel_joined_mapping $(BUILD)/inspect_spuparallel_image_close
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394"' "$(SPUPARALLEL_ELF)"
	$(BUILD)/spu_joined_mapping_tests "$(SPUPARALLEL_ELF)"
	$(BUILD)/inspect_spuparallel_image_close "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-joined-image-close
	$(BUILD)/inspect_spuparallel_joined_mapping "$(SPUPARALLEL_ELF)" --spu-limits-fstat teardown-joined-mapping


# Authentic third FIFO logical pending flip; no completion or signal.
RSXTEST_PENDING_FLIP_MODE ?=
RSXTEST_FRAME2_REFERENCE_DIR ?=
.PHONY: test-public-psl1ght-rsxtest-original-pending-flip
test-public-psl1ght-rsxtest-original-pending-flip: $(OBJ) $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp
	@test -n "$(RSXTEST_ELF)" -a -n "$(FONT_WITNESS_DIR)" -a -n "$(INDEXED_FONT_EXPECTED_RGB)"
	cd "$(FONT_WITNESS_DIR)" && sha256sum -c "$(abspath $(RSX_FONT_SRC)/WITNESS-SHA256.txt)"
	printf '%s  %s\n' b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b "$(RSXTEST_ELF)" af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693 "$(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin" 488c99f6121c280e23b0977938b5d297850a808f633e4442130d571b14a130fb "$(INDEXED_FONT_EXPECTED_RGB)" 7fd5de99c0d38e4cf4af06231e241b201b6c63ec56dabc4115f7561f08a2f806 "$(BUILD)/rsxtest-ideal-raster/separate.depth.bin" 1716933593de23c305a04d27399ccf42c75f338add56bca91c7428fcf973d8c2 "$(BUILD)/rsxtest-shader-witness/fp/sphere-fp.bin" 692e051ef3b6b3b4ec3737c56e64fa4946134078f51dfc7d9a16ebe239ece015 "$(BUILD)/rsxtest-shader-witness/fp/donut-fp.bin" | sha256sum -c -
	mkdir -p $(BUILD)/original-pending-flip-output
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(RSX_ORDERED_BUILD)" -I"$(RSX_ORDERED_SRC)" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" -I"$(RSX_FONT_SRC)" tests/original_rsxtest_pending_flip_tests.cpp "$(RSX_ORDERED_SRC)/indexed_draw.cpp" "$(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp" "$(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_exact.cpp" "$(RSX_SHADER_DIAGNOSTIC_SRC)/vp/rsxtest_diffuse_rounded.cpp" "$(RSX_FONT_SRC)/font_draw.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $(BUILD)/original-pending-flip-tests
	@if [ -n "$(RSXTEST_FRAME2_REFERENCE_DIR)" ]; then printf '%s  %s\n' c3c15994a4ef9445464d3520f52f31f5b8328d086490861b0a6465891df44cb4 "$(RSXTEST_FRAME2_REFERENCE_DIR)/frame2-sphere-fp.bin" ed03cf99a4a1eb21e255b613485eaa4e16d6e38043f98af3e43c3b803914521d "$(RSXTEST_FRAME2_REFERENCE_DIR)/frame2-donut-fp.bin" a0afff591c10126cd8cdb70d2481e9159e6326f2b94fc17d0c648901b4e374b0 "$(RSXTEST_FRAME2_REFERENCE_DIR)/frame2.rgb.bin" db9ce2542617e47ad30c31a2fdc983cfd9b423f45002aef9807d7c2585300a1f "$(RSXTEST_FRAME2_REFERENCE_DIR)/frame2.depth.bin" | sha256sum -c -; fi
	$(BUILD)/original-pending-flip-tests "$(RSXTEST_ELF)" "$(BUILD)/rsxtest-shader-witness/mesh/actual-second-fifo.bin" "$(BUILD)/original-pending-flip-output" "$(INDEXED_FONT_EXPECTED_RGB)" "$(BUILD)/rsxtest-ideal-raster/separate.depth.bin" "$(BUILD)/rsxtest-shader-witness/fp/sphere-fp.bin" "$(BUILD)/rsxtest-shader-witness/fp/donut-fp.bin" $(RSXTEST_PENDING_FLIP_MODE) $(if $(RSXTEST_FRAME2_REFERENCE_DIR),"$(RSXTEST_FRAME2_REFERENCE_DIR)")
	@if [ -z "$(RSXTEST_PENDING_FLIP_MODE)" ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = valid ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = wait-valid ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = completion-valid ]; then printf '%s  %s\n' 3b1d4308a142ae699fd0e7368b7234b0b655e92c7fa97b8593deb7de8ab3e26e "$(BUILD)/original-pending-flip-output/actual-third-fifo.bin" | sha256sum -c -; fi
	@if [ -z "$(RSXTEST_PENDING_FLIP_MODE)" ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = wait-valid ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = completion-valid ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = fourth-all ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = wait-fourth-valid ]; then printf '%s  %s\n' 83dd0324b0d1340e28fa23213add6cf6bfa6d9f588b2b3442b7e6390fee04ee5 "$(BUILD)/original-pending-flip-output/actual-fourth-fifo.bin" | sha256sum -c -; fi
	@if [ "$(RSXTEST_PENDING_FLIP_MODE)" = fourth-all ] || [ "$(RSXTEST_PENDING_FLIP_MODE)" = wait-fourth-valid ]; then printf '%s  %s\n' a0afff591c10126cd8cdb70d2481e9159e6326f2b94fc17d0c648901b4e374b0 "$(BUILD)/original-pending-flip-output/live-second.rgb.bin" db9ce2542617e47ad30c31a2fdc983cfd9b423f45002aef9807d7c2585300a1f "$(BUILD)/original-pending-flip-output/live-second.depth.bin" 700c91d1b52210eb5f502a40b1c59f33567748af57d0dbaf7a7851f4248afc74 "$(BUILD)/original-pending-flip-output/live-first.xrgb.bin" | sha256sum -c -; fi

# Group exception attachment is separate from all-thread USER-port bindings.
.PHONY: test-public-psl1ght-spu-group-exception-queue
$(BUILD)/spu_group_exception_owned_tests: tests/optional/spu_group_exception_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-psl1ght-spu-group-exception-queue: $(BUILD)/spu_group_exception_owned_tests $(BUILD)/inspect_psl1ght_spurs_startup
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"; assert hashlib.sha256(open(sys.argv[2],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPUTHREAD_ELF)" "$(SPURS_ELF)"
	$(BUILD)/spu_group_exception_owned_tests "$(SPUTHREAD_ELF)"
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-instance-review > "$(BUILD)/spurs-exception-queue-gate-off.log"
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-instance-review-exception-queue > "$(BUILD)/spurs-exception-queue-gate-on.log"
	$(PYTHON) -c 'import pathlib,sys; assert pathlib.Path(sys.argv[1]).read_bytes()==pathlib.Path(sys.argv[2]).read_bytes()' "$(BUILD)/spurs-exception-queue-gate-off.log" "$(BUILD)/spurs-exception-queue-gate-on.log"

.PHONY: test-spu-xorhi-084
test: test-spu-xorhi-084
test-spu-xorhi-084: $(BUILD)/spu_xorhi_084
	$(BUILD)/spu_xorhi_084
$(BUILD)/spu_xorhi_084: tests/spu_xorhi_084.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_xorhi_084: tools/inspect_public_spu_xorhi_084.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

# Same-process local PPU ports and immediate owned FIFO delivery.
.PHONY: test-public-psl1ght-ppu-local-event-port
$(BUILD)/ppu_local_event_port_tests: tests/optional/ppu_local_event_port_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-psl1ght-ppu-local-event-port: $(BUILD)/ppu_local_event_port_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243"' "$(SPUTHREAD_ELF)"
	$(BUILD)/ppu_local_event_port_tests "$(SPUTHREAD_ELF)"

# Sparse owned single-main semaphore prerequisite (no scheduler or SPURS init).
.PHONY: test-public-psl1ght-spurs-sparse-owned-semaphores
$(BUILD)/spurs_sparse_semaphore_owned_tests: tests/optional/spurs_sparse_semaphore_owned_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-public-psl1ght-spurs-sparse-owned-semaphores: $(BUILD)/spurs_sparse_semaphore_owned_tests
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	$(BUILD)/spurs_sparse_semaphore_owned_tests "$(SPURS_ELF)"

# Opt-in owned, single-main lightweight condition variable lifecycle/timeout.
.PHONY: test-lwcond-reference
$(BUILD)/lwcond_reference_tests: tests/optional/lwcond_reference_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-lwcond-reference: $(BUILD)/lwcond_reference_tests
	$(PYTHON) -B tools/make_lwcond_reference_fixture.py $(BUILD)/lwcond-reference.elf
	$(BUILD)/lwcond_reference_tests $(BUILD)/lwcond-reference.elf

.PHONY: test-spu-cgx-085
test: test-spu-cgx-085
test-spu-cgx-085: $(BUILD)/spu_cgx_085
	$(BUILD)/spu_cgx_085
$(BUILD)/spu_cgx_085: tests/spu_cgx_085.cpp $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/inspect_public_spu_cgx_085: tools/inspect_public_spu_cgx_085.cpp tools/inspect_public_spu_sfx_068.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

# Self-contained authored condition lifecycle in default conformance suite.
test: test-lwcond-reference

# Read-only input classification; all fixtures authored locally.
.PHONY: test-cli-input-signature-gate
test: test-cli-input-signature-gate
test-cli-input-signature-gate: $(APP)
	$(PYTHON) tests/test_cli_input_signature_gate.py $(APP) -v

# Authored valid compact ELF with a zero-file TLS template at a PT_LOAD end.
.PHONY: test-elf-tls-tail
$(BUILD)/elf_tls_tail_tests: tests/optional/elf_tls_tail_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@
test-elf-tls-tail: $(BUILD)/elf_tls_tail_tests
	$(PYTHON) -B tools/make_elf_tls_tail_fixture.py $(BUILD)/elf-tls-tail.elf
	$(BUILD)/elf_tls_tail_tests $(BUILD)/elf-tls-tail.elf
test: test-elf-tls-tail

# Explicit existing CELL_LV2 bounded process-record image-only profiles.
.PHONY: test-cell-process-preflight-cli
test: test-cell-process-preflight-cli
test-cell-process-preflight-cli: $(APP)
	$(PYTHON) tests/test_cell_process_preflight_cli.py $(APP) -v
	$(PYTHON) tests/test_public_plaintext_loader_selection.py -v

# Import-free baseline descriptors: exact metadata, no generated stubs.
.PHONY: test-prx-empty
test: test-prx-empty
$(BUILD)/prx_empty_tests: tests/prx_empty_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-prx-empty: $(APP) $(BUILD)/prx_empty_tests
	$(PYTHON) tools/make_prx_empty_fixture.py $(BUILD)/empty-v2.elf
	$(PYTHON) tools/make_prx_empty_fixture.py $(BUILD)/empty-v2compact.elf --compact
	$(PYTHON) tools/make_prx_empty_fixture.py $(BUILD)/empty-v4.elf --version 4 --compact
	$(BUILD)/prx_empty_tests $(BUILD)/empty-v2.elf $(BUILD)/empty-v2compact.elf $(BUILD)/empty-v4.elf
	$(PYTHON) tests/prx_empty_cli.py $(APP) -v

# All compatible existing open SPURS startup prerequisites, without instance initialization.
.PHONY: test-public-psl1ght-spurs-combined-prerequisites
test-public-psl1ght-spurs-combined-prerequisites: $(BUILD)/inspect_psl1ght_spurs_startup
	$(PYTHON) -c 'import hashlib,sys; assert hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest()=="a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6"' "$(SPURS_ELF)"
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-instance-review > "$(BUILD)/spurs-combined-gate-off.log"
	$(BUILD)/inspect_psl1ght_spurs_startup "$(SPURS_ELF)" --spu-limits-instance-review-combined > "$(BUILD)/spurs-combined-gate-on.log"
	$(PYTHON) -c 'import pathlib,sys; assert pathlib.Path(sys.argv[1]).read_bytes()==pathlib.Path(sys.argv[2]).read_bytes()' "$(BUILD)/spurs-combined-gate-off.log" "$(BUILD)/spurs-combined-gate-on.log"

# Optional pinned open FPU diagnostic; no fixture fetched or bundled.
$(BUILD)/inspect_public_spu_frest_boundary: tools/inspect_public_spu_frest_boundary.cpp tools/inspect_public_spu_printf_drain_065.cpp $(BUILD)/spu_printf_event.o $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu_printf_event.o $(OBJ) $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-cntb-086
test: test-spu-cntb-086
test-spu-cntb-086: $(BUILD)/spu_cntb_086
	$(BUILD)/spu_cntb_086
$(BUILD)/spu_cntb_086: tests/spu_cntb_086.cpp $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-ppu-vmx-partial-memory
test: test-ppu-vmx-partial-memory
test-ppu-vmx-partial-memory: $(BUILD)/ppu_vmx_partial_memory_tests
	$(BUILD)/ppu_vmx_partial_memory_tests
$(BUILD)/ppu_vmx_partial_memory_tests: tests/ppu_vmx_partial_memory_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-ppu-lhax
test: test-ppu-lhax
test-ppu-lhax: $(BUILD)/ppu_lhax_tests
	$(BUILD)/ppu_lhax_tests
$(BUILD)/ppu_lhax_tests: tests/ppu_lhax_tests.cpp $(BUILD)/memory.o $(BUILD)/ppu.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fsmb-087
test: test-spu-fsmb-087
test-spu-fsmb-087: $(BUILD)/spu_fsmb_087
	$(BUILD)/spu_fsmb_087
$(BUILD)/spu_fsmb_087: tests/spu_fsmb_087.cpp $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fsmh-088
test: test-spu-fsmh-088
test-spu-fsmh-088: $(BUILD)/spu_fsmh_088
	$(BUILD)/spu_fsmh_088
$(BUILD)/spu_fsmh_088: tests/spu_fsmh_088.cpp $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: test-spu-fsm-089
test: test-spu-fsm-089
test-spu-fsm-089: $(BUILD)/spu_fsm_089
	$(BUILD)/spu_fsm_089
$(BUILD)/spu_fsm_089: tests/spu_fsm_089.cpp $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(BUILD)/spu.o $(BUILD)/spu_elf.o $(BUILD)/memory.o $(BUILD)/mfc.o $(BUILD)/dma.o $(LDFLAGS) $(LDLIBS) -o $@

# Owned single-main stack-page metadata reference, never enabled by CLI.
.PHONY: test-owned-main-stack-page-query
test: test-owned-main-stack-page-query
$(BUILD)/owned_main_stack_page_query_tests: tests/owned_main_stack_page_query_tests.cpp $(OBJ) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
test-owned-main-stack-page-query: $(BUILD)/owned_main_stack_page_query_tests
	$(BUILD)/owned_main_stack_page_query_tests

# Experimental witness-dependent authored two-epoch renderer regression.
# Deliberately not a default test, requires the separately reviewed second
# logical event implementation and pinned external public witness fixtures.
.PHONY: test-owned-indexed-two-epoch
$(BUILD)/owned_indexed_two_epoch_tests: tests/optional/owned_indexed_two_epoch_tests.cpp $(OBJ) $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp $(RSX_ORDERED_SRC)/indexed_draw.cpp $(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp $(RSX_ORDERED_VP_CPP) $(RSX_FONT_SRC)/font_draw.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(RSX_ORDERED_BUILD)" -I"$(RSX_ORDERED_SRC)" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" -I"$(RSX_FONT_SRC)" $< "$(RSX_ORDERED_SRC)/indexed_draw.cpp" "$(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp" $(RSX_ORDERED_VP_CPP) "$(RSX_FONT_SRC)/font_draw.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $@
test-owned-indexed-two-epoch: $(BUILD)/owned_indexed_two_epoch_tests
	@test -n "$(OWNED_INDEXED_WITNESS_DIR)" -a -n "$(OWNED_INDEXED_REF_DIR)"
	mkdir -p "$(BUILD)/owned-indexed-two-epoch"
	$(PYTHON) -B tools/make_owned_indexed_two_epoch_fixture.py "$(OWNED_INDEXED_WITNESS_DIR)" "$(BUILD)/owned-indexed-two-epoch/initialized.elf"
	$(PYTHON) -B tools/make_owned_indexed_two_epoch_fixture.py "$(OWNED_INDEXED_WITNESS_DIR)" "$(BUILD)/owned-indexed-two-epoch/omit-init.elf" --omit-owned-label-init
	$(BUILD)/owned_indexed_two_epoch_tests "$(BUILD)/owned-indexed-two-epoch/initialized.elf" "$(OWNED_INDEXED_REF_DIR)" valid
	$(BUILD)/owned_indexed_two_epoch_tests "$(BUILD)/owned-indexed-two-epoch/initialized.elf" "$(OWNED_INDEXED_REF_DIR)" gate-off
	$(BUILD)/owned_indexed_two_epoch_tests "$(BUILD)/owned-indexed-two-epoch/omit-init.elf" "$(OWNED_INDEXED_REF_DIR)" omit-init

# Explicit second wait-acquire prefix diagnostic; no default target dependency.
# Pinned public witness inputs include the separate observed sixth FIFO. The
# authored guest is generated locally and does not embed reference images.
.PHONY: test-owned-indexed-second-acquire
$(BUILD)/owned_indexed_second_acquire_tests: tests/optional/owned_indexed_second_acquire_tests.cpp $(OBJ) $(RSX_ORDERED_BUILD)/fp_engine.generated.hpp $(RSX_ORDERED_SRC)/indexed_draw.cpp $(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp $(RSX_ORDERED_VP_CPP) $(RSX_FONT_SRC)/font_draw.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$(RSX_ORDERED_BUILD)" -I"$(RSX_ORDERED_SRC)" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/vp" -I"$(RSX_SHADER_DIAGNOSTIC_SRC)/fp" -I"$(RSX_FONT_SRC)" $< "$(RSX_ORDERED_SRC)/indexed_draw.cpp" "$(RSX_ORDERED_SRC)/indexed_draw_snapshot.cpp" $(RSX_ORDERED_VP_CPP) "$(RSX_FONT_SRC)/font_draw.cpp" $(OBJ) $(LDFLAGS) $(LDLIBS) -lgmpxx -lgmp -o $@
OWNED_SECOND_ACQUIRE_MODES ?= prefix-valid prefix-gate-off no-event bad-header bad-slot bad-value bad-suffix stale-history stale-label stale-slot truncated
test-owned-indexed-second-acquire: $(BUILD)/owned_indexed_second_acquire_tests
	@test -n "$(OWNED_INDEXED_WITNESS_DIR)" -a -n "$(OWNED_INDEXED_REF_DIR)"
	mkdir -p "$(BUILD)/owned-indexed-second-acquire"
	$(PYTHON) -B tools/make_owned_indexed_second_acquire_fixture.py "$(OWNED_INDEXED_WITNESS_DIR)" "$(BUILD)/owned-indexed-second-acquire/initialized.elf"
	@set -e; for mode in $(OWNED_SECOND_ACQUIRE_MODES); do $(BUILD)/owned_indexed_second_acquire_tests "$(BUILD)/owned-indexed-second-acquire/initialized.elf" "$(OWNED_INDEXED_REF_DIR)" $$mode; done
