# Cellseed 0.27: scalar FPU арифметика и конверсия

> Исторический этап. Начиная с 0.30 доступны FSQRT/FSQRTS, см. [0.30](PPU-030-SQRT.md); исходный Float Arithmetic теперь останавливается на FRES.

В 0.25 оригинальные Float Arithmetic и Float Conversion естественно
останавливались на FADD и FRSP. В открытом graphics primitives после
дальнейшей реализации GCM первым отсутствующим вычислительным opcode
стал FCFID (0xfc006e9c), затем FDIVS (0xec0c0024). Эти операции входят
в этап 0.27, а не являются подменой результата графического теста.

## Реализовано

Все нижеописанные вычислительные инструкции работают в ограниченной
IEEE-среде RN=nearest-even, все exception-enable отключены, NI=0;
FCTIWZ/FCTIDZ используют заданное инструкцией округление к нулю.
Любой другой режим останавливается до изменения архитектурного состояния.

* FADD/FSUB и FADDS/FSUBS с Rc и без. Выровненные целые significand,
  три guard/round/sticky бита, нормализация, округление без host FP.
  Обрабатываются ±0, subnormal, infinity, signaling/quiet NaN, точное
  взаимное уничтожение операндов, переполнение и underflow.
* FMUL (binary64) и FDIV/FDIVS (binary64/binary32). Для FMUL полное
  106-битное произведение собирается из двух 64-битных половин,
  переносимых без __int128; для деления — restoring division нормализованных
  significand с остатком для sticky. Нет опасного host деления на ноль.
  FMULS уже существует с 0.24. Все single-precision арифметические операции
  требуют точно представимых в binary32 исходных FPR; неподходящие источники
  возвращают model-limit без побочных эффектов.
* FRSP: корректное round-to-binary32 из произвольного binary64, результат
  точно представляется в FPR binary64; payload NaN сохраняется в пределах
  single format, signaling NaN quieted с VXSNAN.
* FCFID: произвольный signed64 raw FPR → binary64 nearest-even. Полностью
  охвачены INT64_MIN/MAX и точные ties без переполнения host.
* FCTIW/FCTIWZ/FCTID/FCTIDZ: floating-to-signed 32/64, rounded magnitude,
  проверка диапазона до изменения состояния, архитектурные invalid
  saturation endpoints и NaN invalid result. Для FCTIW верхние 32 бита
  архитектурно неопределены; модель выбирает знаковое расширение.
  Неопределённый FPRF при integer conversion выбран равным нулю.
* FR/FI, FPRF, sticky FX, OX/UX/XX/ZX, VXSNAN/VXISI/VXIDI/VXZDZ/VXIMZ/VXCVI
  и derived VX/FEX. CR1 обновляется только при Rc. Underflow при disabled
  exception определяется tininess до округления и loss of accuracy.
  Для disabled overflow FR архитектурно неопределён; новые arithmetic/FRSP
  выбирают 1 (рост величины до infinity), старый FMULS оставляет 0.
  Reserved A/X формы отклоняются. FSQRT и fused/estimate операции ещё не
  реализованы.

Первичный источник: [Power ISA v2.03 Book I](https://powerpc.dev/general/PowerISA_203_Final_Public.pdf),
§4.2–4.6 и Appendix A.1–A.3.

## Независимая проверка

make test-ppu-fpu-027 / ppu_fpu_027_tests.exe — 70 255 состояний,
сравниваются step/run, вся PPU архитектура и память. Числовой результат
проверяется отдельным IEEE RN host oracle, sticky статус и FR/FI — с
помощью независимого точного 4608-битного integer oracle на общей сетке
2^-2200 (точное сложение/вычитание, произведение и сравнение частного
умножением обратно). Runtime эти host FP операции не использует.
Проверены NaN/Inf, знаки нуля, subnormals, ties, границы 32/64, алиасы
регистров, reserved opcode и запрещённая FP среда.

## Оригинальные программы (не завершены)

Оригинальные открытые plaintext ELF от
[ps3autotests, фиксированной ревизии](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu)
выполнялись без изменения, файлы не входят в пакет.

| Тест | Выполнено инструкций | RAMFS | Pending | Полный эталон | Точный сырой начальный префикс |
| --- | ---: | ---: | ---: | ---: | ---: |
| Float Arithmetic | 63 328 160 | 327 680 | 56 320 | 875 520 | 48 000 |
| Float Conversion | 1 694 778 | 0 | 11 312 | 26 880 | 2 240 |

Arithmetic дошёл до неизвестного FSQRT (0xfc00002c, pc=0x11788),
Conversion — до STFS, у которого input raw integer не входит в
архитектурно определённый диапазон конверсии Store Single (pc=0x10f40,
0xd01f01d0). Гостевой файл не закрыт, штатного выхода нет.

Сырой вывод после первого отличия **не** считается побайтно совпавшим:
публичный C++ тест FLOAT использует 64-битное чтение из 32-битного
float, включая постороннее соседнее слово. Независимая диагностика
сравнивает все реально вычисленные поля в 6 400 строках Arithmetic и
202 строках Conversion после фиксированного исключения соседнего
слова у float-итераций, а также архитектурно неопределённого FR
только у disabled-overflow FMULS. Никакие другие FPSCR/CR поля, результат
или индекс не исключены. Это частичная проверка определённых полей,
не полный побайтовый тест. SHA-256 исходных ELF и канонического
префикса независимо закреплены. Проверено обычным CLI и отдельным
read-only наблюдателем, который различает реальную запись RAMFS и
незаписанный гостевой FILE-буфер. Обычная граница отказа проверяется
также на бюджете ровно до неподдержанной/ограниченной инструкции.

Воспроизведение:

    make -j4 all build/inspect_cpu_output test-ppu-fpu-027
    python3 -B tools/verify_public_fp_prefix.py build/cellseed \
        fixtures/ppu_float_arithmetic.ppu.elf fixtures/ppu_float_conversion.ppu.elf

В этих тестах не проверяются GPU, полноценный запуск PS3-коммерческой
игры или игровые FPS.
