# Что известно о границе syscall 988

В восстановленной Cellseed 0.22 на Linux вновь выполнены три неизменённых
[открытых CPU ELF](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu).
Результаты `tools/verify_public_cpu_ram.py` совпали с архивным отчётом:

| Тест | Guest instructions | RAMFS | Pending C stdio | Полный эталон |
|---|---:|---:|---:|---:|
| Branch | 7715591 | 0 | 41490 | 41490 |
| Integer Compare | 11640301 | 0 | 51424 | 51424 |
| Integer Shift | 26917589 | 131072 | 32128 | 163200 |

SHA-256 каждого полного **наблюдаемого** результата совпал с опубликованным expected. Это не означает, что весь файл записан гостем: выхода процесса нет, ненаписанный хвост остаётся внутри C stdio.

Новый read-only `tools/inspect_public_exit.py` проверяет хеши входных ELF, находит соответствующий executable PT_LOAD и декодирует слова инструкций. У всех шести закреплённых ELF (включая Logical, Rotate, Arithmetic из 0.23) `.exit+0x20` является syscall 988. Оригинальный статус сохранён в r29; непосредственно перед SC гостевой код устанавливает r3=1, r4=0. Статические последующие BL ведут к `__exit_user_prx_modules`, `__call_functions_registered_with_atexit`, `__fini` и `_Exit`. Эти инструкции **не исполнялись** после остановки.

[Таблица syscall RPCS3](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp) указывает на незавершённое обозначение debug PPU handler, а не sys_process_exit; реализация и ABI неизвестны. Поэтому 988 не заменяется успешным кодом, fflush не форсируется, а процесс остаётся незавершённым. Это конкретная граница дальнейшего исследования.

```sh
python3 -B tools/inspect_public_exit.py /path/ppu_branch.ppu.elf /path/ppu_integer_compare.ppu.elf /path/ppu_integer_shift.ppu.elf
```

Скрипт не изменяет ELF и не выполняет ни одной гостевой инструкции.
