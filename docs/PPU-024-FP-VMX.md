# Cellseed 0.24: первые scalar FPU и VMX операции PPU

> Исторический этап. Начиная с 0.25 VMULOUB и другие целочисленные VMX операции поддержаны; тест VPU заполняет ограниченный TTY буфер. См. [0.25](PPU-025-VMX.md). Для новых FADD/FSUB/FMUL/FDIV/FRSP/FCFID/FCTI см. [0.27](PPU-027-FPU.md).

Исходная 0.23 останавливалась на реальном LFS в открытых ELF Float Load,
Float Arithmetic, Float Compare, Float Conversion, FPU и VPU; Float Store
останавливался на LFD. Никакого подменённого результата или изменения ELF.

## Реализовано

* 32 FPR (сырые 64-битные слова), FPSCR (32 бита), 32 VR (128-битные
  big-endian значения) и VSCR (32 бита). Нулевые начальные значения
  относятся к данному функциональному профилю, не ко всем режимам PS3.
* LFS/LFD/STFS/STFD и их update/indexed/indexed-update формы, STFIWX.
  LFS сохраняет точную binary32 → binary64 конверсию, включая знак нуля,
  subnormal и payload/quiet bit NaN. STFS использует преобразование битов,
  определённое Power ISA 2.03, §4.6.3, **не** округляющий host cast.
  Архитектурно неопределённые результаты STFS для слишком малой ненулевой
  величины не моделируются; возвращается model-limit без побочных эффектов.
  Невалидная update-форма RA=0 отвергается.
* FMR/FNEG/FABS/FNABS, включая Rc (копирование FX/FEX/VX/OX в CR1).
  Нет вычислений хоста над NaN-полями FPR.
* FCMPU/FCMPO: сравнение произвольных binary64 входов, включая ±0,
  subnormal, ±∞, quiet/signaling NaN; обновление выбранного CR-поля и
  FPCC. VE=1 или NI=1 останавливают эту модель до побочных эффектов.
* MTFSFI, MTFSF, MTFSB0, MTFSB1, MFFS, включая Rc. VX/FEX выводятся из
  реальных битов исключений и enable, не записываются напрямую. У MFFS
  верхнее слово архитектурно неопределено; модель выбирает quiet-NaN marker
  `0xfff80000`, младшее слово содержит FPSCR. Это не заявление о
  конкретных неопределённых битах оригинального Cell. Открытый Float
  Compare имеет побочный STFS таких MFFS-данных (переменная не используется
  для сравнения); маркер позволяет выполнить обычную определённую STFS
  без специальной обработки ELF. Вывод берётся из реального низкого слова
  отдельного MFFS.
* FMULS: только IEEE RN=nearest-even, все FP exception-enable отключены,
  оба FPR точно представимы в binary32. 24×24-битное целое произведение,
  нормализация, округление, underflow/overflow, IEEE special cases,
  FR/FI/FPRF и липкие флаги; у disabled overflow FR неопределён и выбран
  ноль. Другие среды и неразрешённые операнды — model-limit; FADD, FRSP,
  и другие ещё не поддержаны.
* VMX: LVX/LVXL/STVX/STVXL, LVE(B/H/W)X, STVE(B/H/W)X. Адрес
  выровнен вниз по размеру элемента/вектора, хранятся big-endian байты.
  Неопределённые незагруженные байты LVE-форм обнуляются. Полная проверка
  диапазона памяти предшествует любой частичной записи или загрузке.
  LVXL/STVXL hint не влияет на функциональную память.
* VMX VAND/VANDC/VOR/VXOR/VNOR, VADD/VSUB (byte/halfword/word modulo,
  unsigned/signed saturating и word carry), MT/MFVSCR, sticky SAT.
  VMX integer операции не меняют FPSCR/CR/XER; биты VSCR.NJ/SAT отдельно.
  Неизвестные XO отклоняются. VMULOUB остаётся неподдержанным.

Первичный источник: [Power ISA v2.03, Book I](https://powerpc.dev/general/PowerISA_203_Final_Public.pdf),
§4.2, 4.3, 4.6, 5.3, 5.7, 5.9, 5.11.

## Проверка

`make test-ppu-fp-vmx` / `ppu_fp_vmx_tests.exe` — 123 537 независимых
состояний; для каждого сравниваются single-step и run с полным состоянием
32 GPR, 32 FPR, 32 VR, CR/XER/FPSCR/VSCR, PC/LR/CTR и содержимым памяти.
Проверены исключения модели, reserved-формы, наложения регистров, r0,
границы памяти, raw special values. FP oracle использует независимое
точное widening и 48-битное произведение двух binary32 в binary64 с
независимым округлением host IEEE, плюс таблицы отдельного NaN oracle;
VMX oracle — поразрядное сложение/заём и big-endian bit walk.

Оригинальные публичные plaintext ELF от
[ps3autotests, фиксированная ревизия](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu)
проверялись отдельно, без включения в дистрибутив и изменения гостевых файлов.

| Тест | Выполнено инструкций | RAMFS | Pending | Полный эталон |
| --- | ---: | ---: | ---: | ---: |
| Float Load | 135 971 | 0 | 1 302 | 1 302/1 302 |
| Float Store | 250 063 | 0 | 1 802 | 1 802/1 802 |
| Float Compare | 13 548 374 | 65 536 | 3 264 | 68 800/68 800 |

Общий результат — 71 904 точных байта, из них 65 536 реально записаны
в RAMFS, остальные находятся в гостевом FILE. Все три ELF останавливаются
на syscall 988, файл не закрыт, штатного выхода нет.

Оригинальный VPU естественно дошёл до VMULOUB (`pc=0x119f0`,
`opcode=0x10010008`, 261 628 инструкций). В реальном TTY 0 выведено
1 280 точных байтов (20 строк) из 11 757 642 ожидаемых. Это **только
префикс**, а не завершённый тест. RAMFS не создан, syscall или завершения
в этой остановке нет, предел TTY не был увеличен.

После FMULS startup оригинальные Float Arithmetic/Conversion естественно
доходят до FADD/FRSP, соответственно; это следующие неподдержанные
операции, не завершённые тесты.

```sh
make -j4 all build/inspect_cpu_output test-ppu-fp-vmx
python3 -B tools/verify_public_cpu_ram.py build/cellseed \
  fixtures/ppu_float_load.ppu.elf fixtures/ppu_float_store.ppu.elf \
  fixtures/ppu_float_compare.ppu.elf
python3 -B tools/verify_public_vpu_prefix.py build/cellseed fixtures/ppu_vpu.ppu.elf
```

Скрипты проверяют закреплённые SHA-256 исходных ELF, точные хостовые
состояния и SHA результата или префикса. Наблюдатель читает только данные
реального выполнения без изменения CPU или побочных эффектов на хосте.
Никаких замеров игровой производительности, запуска God of War III или GPU
проверки эти тесты не проводят.
