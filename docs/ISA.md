# Покрытие и поведение

Статус: функциональный интерпретатор ограниченного набора инструкций, не потактовая модель Cell. Неизвестные инструкции останавливают выполнение с диагностикой вместо молчаливого пропуска.

## PPU

- Immediate: [subfic](SUBFIC.md), mulli, cmpli, cmpi, addic, addic., addi, addis, ori/oris, xori/xoris, andi./andis.
- Register: [divdu/divduo](DIVDU.md) (с Rc и без), [slw/srw](WORDSHIFT.md) (с Rc и без), [mullw](MULLW.md) (с Rc и без; без OE), divw/divwu (с Rc/OE и без, см. [0.23](PPU-023.md)), [srawi](SRAWI.md) (с Rc и без), [cntlzd](CNTLZD.md) (с Rc и без), [nor](NOR.md) (с Rc и без), [mtcrf/mtcr](MTCRF.md), [mtocrf](MTOCRF.md), [neg/nego](NEG.md) (с Rc и без), [mfcr](MFCR.md), [extsb](EXTSB.md), [extsh](EXTSH.md) и [extsw](EXTSW.md) (с Rc и без), [rlwinm](RLWINM.md) (с Rc и без), [cmplw/cmpld](CMPL.md) (unsigned compare), [cmpw/cmpd](SIGNED-CMP.md) (signed compare), add, subf, addc, adde, addme, addze, subfc, subfe, subfme, subfze (с Rc/OE и без); and, xor, or, eqv, nand, orc, cntlzw (с Rc и без); mulhd/mulhdu/mulhw/mulhwu, rldcl/rldcr, rlwimi/rlwnm (с Rc и без, [0.23](PPU-023.md)); andc, srd, mulld (с Rc и без; mulld также с OE); rldic, [rldicr](RLDICR.md), [rldimi](RLDIMI.md) и [rldicl](RLDICL.md) (с Rc и без); mfspr/mtspr для XER, LR и CTR.
- Control: b, bc, bclr, bcctr (поддерживаемые комбинации); sc только как остановка стенда.
- Memory: [dcbt, только TH=0](DCBT.md), lwz/lwzu, lbz/lbzu, stw/stwu, stb/stbu, lhz/lhzu, lha/lhau, sth/sthu, ld/ldu, lwa, std/stdu, [lwzx](LWZX.md), ldx/stdx. Адрес вычисляется в 64 битах; CLI предоставляет плоские 32 МиБ. Нет MMU, MMIO, системной ABI общего назначения, привилегированного режима или моделирования архитектурных исключений. Доступ к данным в плоской памяти проверяется по размеру, но не моделирует барьеры и все ограничения выравнивания Cell.

- FPU и VMX: отдельные FPR/FPSCR и VR/VSCR; ограниченные операции загрузки/сохранения, сравнения, переноса FP, scalar FADD/FSUB/FMUL/FDIV (double и single), FSQRT/FSQRTS ([0.30](PPU-030-SQRT.md)), FRSP/FCFID/FCTI (nearest-even IEEE, без включённых исключений, FCTI[Z] toward-zero; [0.27](PPU-027-FPU.md)), векторные поэлементные и полноразмерные загрузки/сохранения, логика, целочисленное сложение/вычитание с насыщением или переносом, широкие умножения, суммы, min/max/avg, сравнения и вращения/сдвиги ([0.25](PPU-025-VMX.md)). [Подробности и границы 0.24](PPU-024-FP-VMX.md).

## SPU

- Вызов и возврат: BRSL, обычный BI (D=E=0) и обычный HBR (P=0). [Проверка на GNU/Newlib](SPU-NEWLIB.md).
- Константы и слова: il, ilhu, ila, a, ai, xor, xori, ori, sf, and, ceqi. ROTQBYI и FSMBI проверены [на действительном SPU longjmp](SPU-LONGJMP.md).
- Заполнение памяти: ilh, andi, sfi, cgti, rotqmby, shlqby. [Независимый SPU memset](SPU-MEMSET.md).
- Профиль GCC -O2: HBRP (RO=0), HBRR, NOP, ROTMI, SHLI, CEQ. Подсказки не моделируют время выполнения. [Проверка двух сборок memset](SPU-MEMSET-O2.md).
- Копирование памяти: CLGT, CLGTI (знаковое расширение I10, сравнение без знака) и OR. [Две сборки открытого SPU memcpy](SPU-MEMCPY.md).
- Перекрывающиеся диапазоны: ORC (RA или побитовое НЕ RB). [Два независимых исполняемых файла SPU memmove](SPU-MEMMOVE.md).
- Поиск конца строки: ROTMA, GBB и CLZ. [Две проверенные сборки векторного SPU strlen](SPU-STRLEN.md).
- Сравнение строк: NOR, CLGTB (16 беззнаковых байтов), ROTM и ANDC. [Две проверенные сборки SPU strcmp](SPU-STRCMP.md).
- Двухполосная DFA для +0/положительных нормальных binary64 в режиме nearest-even, FSCRRD/FSCRWR. [Границы, флаги, реальное преобразование uint64 и тесты](SPU-DFA.md).
- Масштабирование и упаковка целых: SHL и SHLQBII. [Точное преобразование uint32 в binary64 тремя SPU-программами](SPU-U32-WIDEN.md), без реализации FP-инструкций.
- Сдвиг всего 128-битного регистра на константное число байтов: SHLQBYI. [Проверены операнды перед DFA](SPU-U64-PREFIX.md) (первый этап).
- Байты и биты: shufb, selb, ceqb, ceqbi. [Сквозной пример: keyed RGBA → BGRA](SPU-BYTES.md).
- Quadwords: lqd/stqd, lqx/stqx, lqa/stqa, lqr/stqr. Адрес маскируется размером local store, нижние четыре бита сбрасываются. Предпочтительный слот — слово 0 (старшие биты).
- Control: lnop, br, bra, brz, brnz, stop. Биты сигнала выводятся как данные стенда; нет прерываний, параллельного планирования, FP и полного набора SIMD-инструкций. [Ограниченные каналы MFC для GET/PUT](MFC-CHANNELS.md) доступны гостевым wrch/rdch в специальном режиме; остальных каналов нет.

## ELF

Только big-endian PPC64 ET_EXEC. Загрузчик сначала проверяет все сегменты, точку входа и диапазоны, затем выполняет копирование. Пересекающиеся сегменты, динамическая линковка и TLS не поддерживаются. Для простых ELFv2-подобных тестов запись e_entry указывает на код; опция --elf-v1 читает из загруженного файла трёхсловный дескриптор точки входа. Это не реализация соглашения о запуске Linux или PS3. Гостевой стек и системные службы не создаются.

## Первичные источники

- [IBM Cell Broadband Engine: официальный индекс SDK 3.0 и материалов ISA](https://public.dhe.ibm.com/linux/cellsdk/docs/)
- [IBM, PowerPC User Instruction Set Architecture Book I, v2.01](https://www.ece.lsu.edu/ee4720/doc/ppc_isa_book1.pdf)
- [IBM, Synergistic Processor Unit Instruction Set Architecture, v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf)
- [System V gABI: загрузка ELF](https://gabi.xinuos.com/elf/08-pheader.html)
- [PowerPC 64-bit ELF ABI v1.9](https://refspecs.linuxfoundation.org/ELF/ppc64/PPC-elf64abi.html)

