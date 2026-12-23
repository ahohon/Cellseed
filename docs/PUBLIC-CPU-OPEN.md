# Three original CPU ELF files: observed pre-VFS boundary

For 0.22 see [the current verification procedure](https://github.com/ahohon/Cellseed/blob/0dd6ccad00ac8f0fb294496f7ba1dba4a254ddbb/docs/BUILD-022.md). The RAMFS
observations and command under 0.21 below describe that historical build only.

This optional, finite check is for the --lv2-cell-page functional profile after LWZX and **before** any guest filesystem support. No ELF, expected trace, source from the external project, or downloaded firmware is bundled. Nothing is downloaded, generated in the guest, intercepted or resumed. A later real filesystem implementation will intentionally change these expectations.

Upstream: [RPCS3/ps3autotests CPU tests at the exact commit](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu). The corresponding ppu_branch, ppu_integer_compare and ppu_integer_shift sources identify GPLv2 and start main by opening an output file. Supply one or more **unchanged plaintext .ppu.elf files**; all lengths and SHA-256 values are validated before the first run.

    python3 tools/verify_public_cpu_open.py --emulator ./build/cellseed /path/to/ppu_branch.ppu.elf /path/to/ppu_integer_compare.ppu.elf
    python3 tests/test_public_cpu_open.py -v

Each report observes the emulator CLI three times. One instruction before SC the stop must be budget, no syscall serviced; at SC and at a large budget, raw system call 801 (sys_fs_open) remains unsupported, 18 imported calls, no guest stdout or normal exit. In this profile the branch and compare executable each retire 3629 instructions at PC 0x17654 and 0x14628 respectively; shift retires 3630 at 0x147b8. All arguments remain guest virtual addresses. This checks a first blocker, **not** any of the programs' final instruction test results.

## 0.21: сравнение обычного профиля и отдельной RAMFS

Профиль `--lv2-cell-page` намеренно остался без файловых вызовов. Профиль `--lv2-cell-page-ramfs` может открыть **только** `/app_home/output.txt` внутри памяти гостя, никогда не в каталоге хоста. Дополнительная проверка не скачивает программы и не передаёт гостю ожидаемые байты:

~~~sh
python3 tools/verify_public_cpu_ram.py build/cellseed /path/ppu_integer_shift.ppu.elf /path/ppu_integer_compare.ppu.elf /path/ppu_branch.ppu.elf
~~~

Проверяется хеш каждого ELF. Обычный и экспериментальный профили запускаются по обе стороны фактической остановки; временный рабочий каталог и ELF должны остаться неизменными. В обычном режиме получаем unhandled syscall 801 после 3630, 3629 и 3629 команд соответственно. С RAMFS все три программы получили гостевой дескриптор; **ноль записей, ноль байтов, незавершённый процесс**. Следующие препятствия: shift → SLD (#4070); compare → DIVD (#11472); branch → DIVD (#15390). Вывод собственной синтетической программы (9 байтов в два write) не является выводом этих сторонних тестов.
