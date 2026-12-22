# Cellseed 0.30: FSQRT/FSQRTS PPU

В 0.27 оригинальный Float Arithmetic достигал FSQRT (0xfc00002c,
pc=0x11788) после 63 328 160 инструкций. Теперь поддерживаются
FSQRT и FSQRTS, с Rc и без.

## Семантика

Ограниченный профиль IEEE round-to-nearest/even с отключёнными
FP exception-enable, NI=0. Для FSQRTS вход в FPR должен быть
точно представим в binary32, как у других scalar single arithmetic
Cellseed. Неподдержанная среда/операнд возвращает model-limit без
изменения архитектурного состояния. Ненулевые зарезервированные
FRA/FRC в A-form отклоняются.

Для конечного положительного входа significand нормализуется, показатель
степени делается чётным. Вычисляется целочисленный restoring square root
концептуального 112-битного radicand для binary64, побитово по парам
(не используется __int128, host sqrt или host FP arithmetic).
Остаток задаёт sticky, после чего выполняется ровно одно округление
с guard/round/sticky. Поэтому положительные subnormal, normal, perfect
square и несколько направленных граничных семейств обрабатываются точно.

±0 сохраняет знак. +Infinity сохраняется. Отрицательный ненулевой
вход (в том числе -Infinity) создаёт QNaN и VXSQRT. Quiet NaN
сохраняет знак/payload, signaling NaN quieted с VXSNAN.
FR/FI, FPRF, XX, FX и derived VX/FEX обновляются соответственно;
CR1 обновляется только при Rc. У положительного конечного square root
нет новых overflow/underflow (корень из любого положительного
binary32 или binary64 представим в normal диапазоне).

Первичный источник: [Power ISA v2.03 Book I](https://powerpc.dev/general/PowerISA_203_Final_Public.pdf),
§4.6.5.1 Floating Square Root [Single], §4.3.2–4.3.6 и §4.4.1.
FRES и FRSQRTE имеют implementation-dependent оценки и в этот narrow
точный патч не входят, явно останавливаются как unsupported.

## Независимая проверка

make test-ppu-sqrt-030 / ppu_sqrt_030_tests.exe:
60 198 состояний с сопоставлением step/run, всей архитектуры PPU,
памяти, CR/FPSCR и причин остановки. Результат сравнивается с отдельным
IEEE RN host sqrt; FR/FI выводятся независимо из точного 128-битного
произведения rounded result × rounded result и масштабированного входа
(поразрядное unsigned умножение и сравнение). Host FP операции есть
только в тесте. Проверены все поля exponent в binary32 и binary64
с восемью направленными significand на показатель, 40 000 детерминированных
случайных raw operand, ±0, NaN, infinity, subnormal, near-square/rounding
границы, source-target aliases, sticky flags и отвергаемые формы.

## Оригинальный тест

В неизменённом публичном plaintext ELF
[ps3autotests/Float Arithmetic, фиксированная ревизия](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/ppu_float_arithmetic)
обе точности square root, включая Rc, естественно исполнились.

- Следующий неподдержанный opcode: FRES 0xec000030, pc=0x11a38.
- Выполнено 64 000 734 инструкций, то есть на 672 574 больше, чем в 0.27.
- RAMFS committed = 327 680; реально полученный незаписанный FILE pending =
  60 880; суммарно 388 560 байт из полного 875 520-байтного эталона.
- Добавились 80 строк square-root, 4 560 новых байт, в pending. Из них
  60 строк совпадают сырым выводом полностью; остальные различаются
  ранее документированным чтением соседнего 32-битного слова в исходном
  PRINT для float. Все 6 480 строк полученного вывода совпадают по
  определённым полям с публичным эталоном.
- Точный непрерывный начальный сырой префикс остаётся 48 000 байт.
  SHA-256 определённых полей полученного префикса:
  4679eb21765eac43fe81de00d4db8c06e81fc56ba069a06f171edec3feda5545.

Воспроизведение (ELF не включён в архив):

    make -j4 all build/inspect_cpu_output test-ppu-sqrt-030
    python3 -B tools/verify_public_fp_prefix.py build/cellseed \
        fixtures/ppu_float_arithmetic.ppu.elf

Pinned verifier проверяет ELF SHA, естественную остановку, RAMFS,
неизменность хостовых файлов, состояние перед отказом, байтовый префикс,
и отдельно SHA определённых полей. Допущения при проекции публичного
вывода не изменены относительно 0.27. Оригинальный guest не закончен,
файл не закрыт, GPU, коммерческая игра и FPS этим тестом не проверяются.
