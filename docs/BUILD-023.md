# Cellseed 0.23: сборка и проверка

Восстановлено из Cellseed-0.22-source.zip, SHA-256
`9e2f9db87479d03c30d4b7561bca9313ebcabc9b7652dd457444fbca9f016ad9`.
Внешние ELF ps3autotests и внешние компиляторы не включены в исходный архив.

## Linux

```sh
make -j3 all test build/inspect_cpu_output
make -C launcher test
```

Дополнительно с установленными Vulkan loader/headers, glslangValidator, spirv-val:

```sh
make -C fp-mov-reference test-vulkan
```

## Windows x64

Из исходников на ПК с Python 3.9+ и Zig 0.14.1:

```powershell
python -B tools/build_023.py --cxx zig --menu --qa --test -j 4
```

Кросс-сборка Windows без исполнения на Linux:

```sh
python3 -B tools/build_023.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
```

Откройте весь распакованный комплект и запустите `CellseedMenu.exe`. Профиль
CELL_LV2 RAMFS 150M предназначен для длинных открытых CPU-тестов. Аргументы
и ограничения профилей отображаются в журнале. `qa/` содержит собственные
регрессионные тесты, а не файлы игр. Сборка PE32+ не является доказательством
нативного исполнения; проверка на Windows выполняется отдельно.

## Результаты объединённой сборки

На Linux полный `make test` завершился с кодом 0. Шесть закреплённых внешних
ELF подтвердили точное совпадение полного наблюдаемого результата, при этом
каждый остановился на неизвестном syscall 988 и не завершил гостевой процесс.

| Тест | Guest instructions | Записано в RAMFS | Pending | Полный эталон |
|---|---:|---:|---:|---:|
| Branch | 7715591 | 0 | 41490 | 41490 |
| Integer Compare | 11640301 | 0 | 51424 | 51424 |
| Integer Shift | 26917589 | 131072 | 32128 | 163200 |
| Integer Logical | 37069481 | 196608 | 30080 | 226688 |
| Integer Rotate | 101591938 | 524288 | 19072 | 543360 |
| Integer Arithmetic | 84233204 | 524288 | 53408 | 577696 |

Отдельный графический стенд: 18 синтетических сцен, 288 из 288 точных
RGBA8 пикселей на программном Vulkan llvmpipe, включая 128 из 128 в новых
сценах MUL. Это не кадры игры и не измерение FPS. God of War III пока не запущена.

Целевой объединённый санитайзерный прогон (`ASan+UBSan`, detect_leaks=0)
для PPU integer, SPU multiply, RAMFS и RSX resources также завершился с кодом 0.
На Linux Zig 0.14.1 собрал исполняемые PE32+ x86-64 с меню, CLI, RSX-демо,
наблюдателем и QA бинарниками. Физический ПК на этом этапе ещё не проверен.
