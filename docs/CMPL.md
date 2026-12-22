# cmplw/cmpld: первая попытка чтения argv

[Следующая стадия: аппаратно-независимое формирование реальных argv/envp и второй импорт](ENTRY-ARGS.md).

Добавлена ровно одна X-form инструкция, primary 31, XO=32. L=0 сравнивает младшие 32 бита двух GPR без знака, L=1 — все 64 бита без знака. BF выбирает один из восьми CR; поле получает LT/GT/EQ и текущий XER.SO. Остальные поля, регистры и сам XER не изменяются. Зарезервированные IBM-биты 9/31 запрещены. r0 — обычный операнд, а не константа. [IBM: Compare Logical](https://www.ibm.com/docs/en/aix/7.1.0?topic=set-cmpl-compare-logical-instruction). Поддержка подписанного cmp{w,d} этим патчем не включается.

* 8 192 побитовых сверок (8 BF, 2 ширины, 2 значения SO, сочетания RA/RB, включая r0 и совпадающие регистры, 8×8 пар). Сравниваются все GPR/CR/XER/CTR/LR, PC, бюджеты 0/1 и один шаг.
* 128 независимо собранных GNU as вариантов проверены на одном ELF как в Cellseed, так и в QEMU/970; положительный результат 0. При перестановке операндов последней строки оба обнаружили ошибку №128. Это отдельная проверка ISA, не запуск PS3 окружения под QEMU.
* Неизменённый внешний [basic.ppu.elf](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/basic) (`0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d`) проходит прежнюю остановку. Он исполняет ровно 48 инструкций, после одного действительного TLS-импорта: `stop=memory-fault pc=0x103c8 opcode=0x80090000 retired=48`. Это чтение `lwz r0,0(r9)` младшей половины 8-байтового argv-слота; r9=4, поскольку начальный r4 был 0. Нулевая страница по-прежнему защищена. До main и вывода не дошёл.

```sh
make -j4 test
python3 tools/test_ppu_cmpl.py --out build/check-cmpl --emulator build/cellseed \
  --cross-prefix powerpc64-linux-gnu- --qemu qemu-ppc64
python3 tools/repro_public_basic.py --emulator build/cellseed /path/to/basic.ppu.elf
```
