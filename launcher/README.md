# Cellseed Menu 0.29 • Windows x64

Меню запускает пять встроенных демонстраций и поддерживает четыре исполняемых и шесть проверочных профиля открытых программ ELF. God of War III пока не запускается. Меню не измеряет игровой FPS.

## Как открыть ELF

Распакуйте весь архив Windows в отдельную папку и откройте **CellseedMenu.exe**. Проверьте, что заголовок окна содержит версию **0.29**, а рядом находится `cellseed.exe` из той же сборки. В левом списке под заголовком **Профиль homebrew** выберите режим, затем нажмите **Проверить файл…** и укажите доверенный файл.

| Профиль | Какие программы принимает | Команда ядра |
| --- | --- | --- |
| PPU · прямой вход | System V ABI 0 с прямой точкой входа | `--elf FILE 100000` |
| CELL_LV2 · TLS | Компактный дескриптор точки входа, ABI 0x66 версии 0, TLS и ограниченный набор импортов | `--lv2-cell-thread FILE 100000` |
| CELL_LV2 · RAMFS | Программы CELL_LV2 с тем же ABI, размером страницы по умолчанию и виртуальным файлом вывода | `--lv2-cell-page-ramfs-summary FILE 50000000` |
| CELL_LV2 · RAMFS 150M | Те же открытые CELL_LV2 ELF, длительные CPU-тесты; увеличенный бюджет исполнения | `--lv2-cell-page-ramfs-summary FILE 150000000` |

| Проверка · compact | Только образ, явный compact CELL_LV2 | `--elf-preflight-cell FILE` |
| Проверка · sparse | Только образ, явный sparse CELL_LV2 | `--elf-preflight-cell-sparse FILE` |
| Проверка · legacy param | Только образ, явный компактный legacy process record | `--elf-preflight-cell-legacy-param FILE` |
| Проверка · PSL1GHT param | Только образ, явный sparse PSL1GHT process record | `--elf-preflight-cell-sparse-psl1ght-param FILE` |
| Проверка · SPU strict | Только статический SPU ELF32 BE, строгий профиль | `--elf-preflight-spu FILE` |
| Проверка · SPU legacy | Только статический SPU ELF32 BE, явный legacy SPUNAME | `--elf-preflight-spu-legacy-name FILE` |

Шесть проверочных режимов не запускают гостя и не передают бюджет инструкций. Они показывают результат проверки полного образа в CLI, включая `guest_started=0 retired=0`; успех означает лишь проверенный образ выбранного профиля, а не работающую программу. Лимит времени проверки — 30 секунд. Автоматического угадывания или перехода к другому профилю нет.

**Для CPU-тестов с выводом в файл** выберите третий профиль (не более 50 млн инструкций). Если оригинальные длительные CPU-тесты исчерпывают этот бюджет, выберите четвёртый профиль **CELL_LV2 · RAMFS 150M**. Гостевая программа может открыть `/app_home/output.txt` в оперативной памяти. После завершения виртуальный файл исчезнет. На диске компьютера он не создаётся. В журнале найдите строку `lv2.ramfs.path`. Поле `bytes` показывает объём данных, а поля `opens`, `writes` и `closes` — количество открытий, записей и закрытий. Чтобы не переполнить журнал, профиль не выводит содержимое файла в `data_hex`. Для проверки отдельных байтов используйте CLI с полным выводом `--lv2-cell-page-ramfs FILE 50000000` (или `150000000` для длительного теста).

Бюджет первых двух профилей составляет 100 000 гостевых инструкций, третьего — 50 000 000, четвёртого — 150 000 000. При открытии меню по умолчанию выбран первый профиль (PPU). Первые три профиля и демонстрации ограничены 30 секундами работы, только явно выбранный четвёртый профиль — 120 секундами. Лимиты 32 МиБ гостевой памяти, 64 МиБ входного файла и 32 КиБ вывода остаются без изменений. Вся остальная проверка локального ELF одинаковая для обоих профилей RAMFS; увеличенный бюджет не означает новые поддерживаемые инструкции, импорты или запуск игры. Код завершения в журнале принадлежит дочернему CLI. В режиме PPU инструкция `sc` останавливает интерпретатор даже при коде 0. Поддержка заголовка ELF не гарантирует поддержку всех инструкций и импортов программы.

Расширение файла не определяет формат. Меню позволяет выбрать обычный локальный файл `.elf`, `.bin`, `.self` или другое имя через фильтр «Все файлы». Сначала оно читает не более четырёх байт. При сигнатуре SCE/SELF (в том числе в файле с расширением `.elf`), неизвестной или неполной сигнатуре оно показывает причину отказа и не запускает гостя. Лишь при настоящей сигнатуре ELF и допустимом размере оно дочитывает фиксированные 60 байт до заголовка ELF64 PPC64 (64 байта–64 МиБ) или 48 байт до заголовка ELF32 SPU (52 байта–4 МиБ), строго по выбранному профилю. Для SPU проверяются big-endian, static ET_EXEC v1, ABI 0, flags 0. Полный образ, включая SPUNAME, проверяет только дочерний CLI. Поддерживаемый по заголовку файл может иметь другое расширение, но это ещё не гарантия совместимости: CLI затем проверяет весь ELF перед исполнением. SELF-контейнеры не валидируются, не интерпретируются и не исполняются; меню не читает их тело. ISO, исполнение SPU ELF из меню и коммерческие игры не поддерживаются. Два профиля SPU выполняют только проверку образа; при отказе strict нет автоматического перехода в legacy.

Сетевые пути, специальные устройства, потоки с двоеточием и символические ссылки на выбранный файл не допускаются. Меню сохраняет read-only дескриптор проверенного локального файла на время запуска для защиты от записи или замены. Выбирайте доверенные файлы. Лимиты не обеспечивают системную изоляцию. Меню через CreateProcessW запускает соседний `cellseed.exe` по абсолютному пути без командной оболочки. CLI читает путь в UTF-16. Установка, сеть и права администратора не нужны.

**Format selection policy (English):** filename extensions are not a format test. The menu reads only the first four bytes for an SCE-family or unknown signature and reports that guest execution has not started. Only a bounded plaintext ELF candidate is admitted to the selected complete header check: 64-byte PPC64 ELF64 (64 MiB cap), or 52-byte SPU ELF32 (4 MiB cap) for the explicit image-only SPU routes. A compatible header alone is not executable validation; the unchanged child ELF loader still validates its full image. The menu performs no SELF extraction, interpretation or decryption.

## Демонстрации

Выберите строку в левом списке и нажмите **Запустить демо**. Для перехода между элементами используйте Tab, для активации кнопки — пробел. Меню запускает одну программу за раз и показывает её stdout, stderr и код завершения. Текст журнала можно копировать.

| Демо | Команда |
| --- | --- |
| PPU | `cellseed.exe --demo-ppu` |
| SPU | `cellseed.exe --demo-spu` |
| MFC | `cellseed.exe --demo-mfc` |
| Планировщик | `cellseed.exe --demo-sched 3` |
| RSX | `rsx-draw.exe synthetic-fifo.bin synthetic-positions.bin` |

## Сборка

Выполняйте команды в каталоге `launcher`.

- Команда `make test` запускает переносимые тесты маршрутизации демо и десяти профилей ELF в Linux/Unix.
- Для LLVM-MinGW UCRT x64 выполните `make win WINCXX=/путь/к/x86_64-w64-mingw32-clang++`. Рядом с `.out/CellseedMenu.exe` разместите собранные отдельно `cellseed.exe`, `rsx-draw.exe` и два файла .bin из таблицы. Их генерирует `rsx-draw-seed/examples/make_fixture.py`.
- Координаты интерфейса уже включены в `src/scene.inc`. Для пересоздания координат и PNG-макета в Linux выполните `python3 tools/design.py` с Pillow и шрифтами DejaVu Sans/Mono. Реальное окно использует системную рамку, Win32 EDIT и доступные шрифты. Проверка маршрутизации не заменяет интерактивную проверку GUI в Windows.

**Image-only menu routes (English):** four new explicit entries expose the existing compact, sparse, legacy-param and PSL1GHT-param CLI preflights. They pass only the executable, flag and selected input (no instruction budget), preserve the original four execution routes, use the same local/read-only/header rules, and report image validation separately from guest execution. No new executable format or loader behavior is added. For the optional real open-fixture menu routing check, run `.out/homebrew-test /path/to/public-fixtures` after `make test`; pair it with the core's `tools/verify_public_plaintext_loader_profiles.py` exact-hash matrix (see `docs/CELL-PROCESS-PREFLIGHT.md`).

**SPU image-only menu routes (English):** both SPU static ELF32 profiles pass the selected flag and input without a budget to the existing strict or explicit legacy-name preflight. The 52-byte header gate checks ELF32 BE, ET_EXEC, EM_SPU, OSABI/ABI version zero, e_flags zero and the ELF32 header size, prior to CLI image validation. The header alone cannot distinguish the SPUNAME variants, so either header-valid SPU file can be sent to either explicitly selected preflight: the strict CLI still rejects historical fixed-32 metadata and the menu does not retry. The eight PPC64 routes keep their previous header/size/ABI gates, and no SPU execution route is added. Pair the public menu regression with `tools/verify_public_spu_preflight.py` for whole-image strict/legacy results and exact fixture hashes.
