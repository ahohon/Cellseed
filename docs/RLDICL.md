# rldicl: первый реальный импорт публичного Hello World

[Следующая стадия: cmpld и подтверждённая попытка доступа к argv](CMPL.md).

Внесена ровно одна разновидность 64-битного вращения — `rldicl[.]`, MD XO=0. В [IBM ISA](https://www.ibm.com/docs/en/aix/7.1.0?topic=is-rldicl-rotate-left-double-word-immediate-then-clear-left-instruction-1) у этой инструкции две шестибитные константы: число позиций циклического сдвига SH и начало маски MB. Сохраняются биты MB…63 по нумерации IBM. **Вращение** может переходить через край, но сама **маска** всегда заканчивается на бите 63, в отличие от `rldic`. При Rc=1 обновляется только CR0 с учётом XER.SO; XER сохраняется. [Псевдонимы](https://www.ibm.com/docs/en/aix/7.2.0?topic=em6bfprsi-64-bit-rotate-shift-extended-mnemonics-power-family-powerpc) используют ту же кодировку. `clrldi r4,r8,32` здесь означает `rldicl r4,r8,0,32`.

**Неизменённый внешний** [basic.ppu.elf](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/basic), SHA-256 `0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d`:

```text
prx.imports=12 supported=2
stop=unsupported-instruction pc=0x103c4 opcode=0x7fbf4040 retired=47
prx.calls=1
ppu.main_tls_initialized=1
```

Выполнены 47 гостевых инструкций против прежних 23. Отдельные прогоны с бюджетами показывают: на 30-й инструкции управление передано настоящему гостевому stub `0x187e8` (в бинарнике `.sys_initialize_tls`); после 38-й PC у первого слова вызывающей системную операцию заглушки Cellseed, но счётчик ещё 0. На 39-й выполнен `sc`, единственный импорт `sysPrxForUser:0x744680a2` и главный TLS инициализирован; на 40-й выполнение возвращено в реальный CRT по `0x103a8`. Выход в `main`, гостевой `Hello World!` и игровой FPS **не наблюдались**. Последующий отказ по `0x103c4` — `cmpld cr7,r31,r8`, unsigned compare регистров, не часть этого патча. Отсутствующий argv не подменялся.

### Проверки

* 65 536 новых полных сравнений состояния с побитовым оракулом: все 64×64 SH/MB, Rc, результат в исходном/отдельном регистре, четыре входных паттерна, SO=0/1, бюджеты 0/1. Остальные непокрытые XO всё ещё останавливаются без побочных эффектов, прежние 65 536 вариантов `rldic` также проходят.
* Независимый GNU as (`-mcell`) собрал 136 вариантов, в том числе `clrldi/srdi/rotldi/rotrdi`, ведущие и младшие биты, оба Rc, результат/CR0/XER. **Один и тот же ELF** исполнили Cellseed и QEMU PPC64/970; обе реализации вернули 0. После намеренного искажения только последнего эталонного результата обе вернули 136. QEMU здесь служит оракулом по ISA для синтетической программы, не эмулирует окружение PS3 и не использовался для запуска публичного homebrew.
* Полный обычный `make test`; отдельные ASan/UBSan-регрессии и хеш-проверяемый внешний CLI-прогон. Никаких внешних бинарников в патче.

```sh
make -j4 test
python3 tools/test_ppu_rldicl.py --out build/check-rldicl --emulator build/cellseed \
  --cross-prefix powerpc64-linux-gnu- --qemu qemu-ppc64
python3 tools/repro_public_basic.py --emulator build/cellseed /path/to/basic.ppu.elf
```
