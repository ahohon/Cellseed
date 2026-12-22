# Самостоятельная PPU-программа из assembly

Этот пример **собирается внешним кросс-ассемблером и линкером**, а не генератором машинных слов Cellseed. Программа freestanding: без libc, гостевого загрузчика ОС, прошивки и библиотек PS3.

~~~sh
# Если GNU Binutils для powerpc64-linux-gnu уже в PATH:
make -j2 test-cross-ppu

# Для иной установки введите путь до общего префикса as/ld/readelf/objdump:
CROSS_COMPILE=/path/to/bin/powerpc64-linux-gnu- make -j2 test-cross-ppu
~~~

Цель требует GNU Binutils с поддержкой ELF64 PowerPC big-endian. Она не устанавливает пакеты и не скачивает ничего. Обычный make test не требует кросс-тулчейн. После проверки каталог build/cross-ppu содержит объектные файлы, полученные ELF, вывод readelf и дизассемблирование objdump.

## Что реально проверено

1. [Исходник assembly](../examples/ppu-cross/sum.S) проходит GNU as -a64 -mbig -mcell. В объектном файле видны настоящие релокации R_PPC64_ADDR16_HA и R_PPC64_ADDR16_LO, а GNU ld -m elf64ppc связывает их по [скрипту размещения](../examples/ppu-cross/guest.ld). Для rodata адрес 0x1f000 требует ненулевого старшего значения и отрицательного младшего смещения, поэтому дефект обработки addis/addi не скрыт адресами в начале памяти.
2. Получаются два статических big-endian PPC64 ELF64 ET_EXEC без незавершённых релокаций: прямой вход 0x1000 (ELF flags abiv2) и дескриптор .opd по адресу 0x1f010 (flags abiv1) с указателем на код 0x1000. У обоих ELF identification ABI Version равна 0; выбор формата входа Cellseed делается явным режимом --elf либо --elf-v1, а не этим полем.
3. Оба файла в Cellseed выполняют 34 гостевые инструкции до sc по адресу 0x104c и возвращают r3=42. Программа проверяет нулевое начало BSS, суммирует четыре слова, сохраняет результат и читает его обратно, затем удваивает через переход с установкой LR и возврат. ELFv1-дескриптор структурно проверен, но программа не использует таблицу TOC в качестве теста реального вызова.
4. Три отрицательные проверки: GNU as собирает настоящий lwsync, который Cellseed отклоняет до исполнения (поддержанный канонический sync отдельно проходит как положительный контроль); лимит в 4 инструкции точно прерывает гостя; режим прямого входа отклоняет ELFv1-дескриптор в сегменте данных.

Подмножество инструкций, которое реально исполнил этот пример: addis (lis), addi (включая li), ld, std, lwz, add, cmpi (cmpdi), bc (bne / bdnz), mtspr (mtctr), b (bl), bclr (blr), sc. sc здесь только завершает raw-стенд: это **не системный вызов Linux или PS3**. Нет гостевого ABI-стека, CRT, динамической загрузки, полного ELFv1/ELFv2 ABI. Отдельная [проверка с кросс-компилятором GCC](PPU-COMPILER.md) запускает простую функцию, скомпилированную из C.

## Как проверено на Linux

Использованы GNU assembler/linker из [официального Debian GNU Binutils для PowerPC64 2.44-3](https://packages.debian.org/trixie/devel/binutils-powerpc64-linux-gnu) на Debian 13 x86-64. Это однократное локальное распаковывание, не системная установка. Для той же версии на совместимом Linux с установленными библиотеками Debian:

~~~sh
mkdir -p build-cross/toolchain
pkg=binutils-powerpc64-linux-gnu_2.44-3_amd64.deb
curl -fSsL --proto '=https' "https://deb.debian.org/debian/pool/main/b/binutils/$pkg" -o "build-cross/$pkg"
printf '%s  %s\n' 9e1eb9615058c1d94c91b3c505ce639912658cc13a7d2a083a1a92fd2b9b1183 "build-cross/$pkg" |
  sha256sum -c -
dpkg-deb -x "build-cross/$pkg" build-cross/toolchain
CROSS_COMPILE="$PWD/build-cross/toolchain/usr/bin/powerpc64-linux-gnu-" \
  LD_LIBRARY_PATH="$PWD/build-cross/toolchain/usr/lib/x86_64-linux-gnu" \
  make -j2 test-cross-ppu
~~~

[Контрольная сумма из Debian](https://packages.debian.org/trixie/amd64/binutils-powerpc64-linux-gnu/download) относится к указанной версии и архитектуре. Настроенный тулчейн из дистрибутива можно использовать напрямую. Файлы дистрибутива не включены в проект.

Ссылки: [GNU as: PowerPC options](https://sourceware.org/binutils/docs/as/PowerPC_002dOpts.html), [PowerPC64 ELF ABI: дескрипторы функций](https://refspecs.linuxfoundation.org/ELF/ppc64/PPC-elf64abi.html). Это проверка короткой программы и цепочки обычных инструментов, не загрузка игры и не замер FPS.

