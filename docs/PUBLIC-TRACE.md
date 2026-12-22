# Сверяем исторические остановки открытого Hello World

`tools/trace_public_basic.py` не ищет и не скачивает файл: нужен локальный [public basic.ppu.elf](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/basic) с указанного коммита, 89100 байт и точный SHA-256. После сверки утилита помещает эти же байты под каноническим именем basic.ppu.elf во временный каталог, контролирует неизменность и удаляет копию по окончании. Исходный файл не изменяется. Каждый бюджет стартует заново в обычном CLI от ELF entry; регистры и PC не подменяются. Это серия независимых отсечек, не отладочная трасса каждой инструкции.

```sh
python3 tools/trace_public_basic.py --expect 0.18 --emulator build/cellseed /path/to/basic.ppu.elf
python3 tools/trace_public_basic.py --expect 0.17 --emulator build/cellseed /path/to/basic.ppu.elf
python3 tools/trace_public_basic.py --expect 0.16 --emulator build/cellseed /path/to/basic.ppu.elf
python3 tools/trace_public_basic.py --expect 0.15 --emulator build/cellseed /path/to/basic.ppu.elf
python3 tools/trace_public_basic.py --expect args --emulator build/cellseed /path/to/basic.ppu.elf
python3 tools/trace_public_basic.py --expect rlwinm --emulator build/cellseed /path/to/basic.ppu.elf
python3 tools/trace_public_basic.py --observe --emulator build/cellseed /path/to/basic.ppu.elf
python3 tests/test_public_trace.py
```

Выберите именно ту версию CLI, которую хотите проверить. `--expect` требует точного совпадения всех заявленных остановок, бюджета, PC, opcode, TLS, счётчика импортов и уровня поддержки; также проверяется реальный код возврата процесса. На несовпадении выводит наблюдённый JSON и завершается с кодом 3. Ожидаемые этапы:

| Этап | Общий итог с бюджетом 10000 |
|---|---|
| args | 113 команд, необработанный sysLwMutexCreate |
| mutex | 124 команды, необработанный syscall 352 |
| memory-info | 126 команд, неподдерживаемый srwi по 0x172e4 |
| rlwinm | 222 команды, неподдерживаемый cmpw по 0x114ac |
| 0.18 | 10937 инструкций, 58 обращений к импортам, точные 13 байтов stdout (канал 0), остановка на необработанном syscall 988. Гостевого exit нет. |
| 0.17 | 3109 инструкций, 19 обращений к импортам, остановка перед RLDIMI (0x180e0). Все каналы TTY пусты; успешного завершения нет. |
| 0.16 | 2959 команд, вход в main и puts, 18 вызовов импортов; NEG в mspace_malloc (PC 0x158d8). Вывода TTY и успешного завершения ещё нет. |
| thread-id | 2857 команд, остановка перед MFCR (0x14d88). |
| 0.15 | 301 команда, extsh; 5/12 импортов поддержано, 6 обращений: TLS и пять созданий мьютексов. Не достигнуты main, TTY или GPU. |
| signed-cmp | 301 команда, неподдерживаемый extsh по 0x114d0 |
| extsh | 2634 команды, необработанный _sys_process_atexitspawn (sysPrxForUser:0x2c847572) |
| exit-hooks | Зарегистрированы два обработчика, 2651 команда, неподдерживаемый extsw перед main |
| extsw | Исполнены main и вход в puts. 2694 команды, необработанный sys_ppu_thread_get_id в блокировке потока вывода |

`--observe` сохраняет фактические stdout/stderr и exit code; код 0 инструмента означает сбор наблюдений, **не** успех гостевого процесса, достижение main или вывод Hello World. Для новых веток сравнивайте сами факты, а не повышайте счётчик вручную. Исторический ELF и внешний эмулятор не входят в пакет.

Профиль 0.18 сверяет каждый из 13 переходов фактического канала 0 до и после записи: первый байт появляется после 3385 команд, в бюджете 10000 видны первые 11, LF появляется после 10751. Финальный контроль использует бюджет 12000.
