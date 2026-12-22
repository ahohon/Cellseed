# Cellseed 0.44: сборка, QA и упаковка / Build and release QA

Выполняйте команды в корне исходников. Скрипты не скачивают и не устанавливают компилятор, библиотеки, внешние программы или игры. Нужны Python 3.9+ и C++20; для Windows x64 под Linux — локально установленный Zig. Исходный архив не включает сторонние ELF, исполняемые файлы, SDK или ключи.

## Сборка / Build

```sh
python3 -B tools/build_044.py --qa --run-qa -j 3
# Windows x64 cross-build (никакого исполнения Windows-бинарников на Linux):
python3 -B tools/build_044.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
# Дополнительно полный native developer suite:
make -j3 all test
```

На Windows при наличии Python и Zig:

```powershell
python -B tools/build_044.py --cxx zig --menu --qa --run-qa -j 3
```

`--test` запускает дополнительные нативные тестовые программы, включая CPU-проверку authored RSX matrix/draw; cross-build не позволяет `--test` и `--run-qa`. В отдельной GPU- и внешней ELF-проверке нужны независимо подготовленные инструменты или входы; они намеренно не входят в этот QA.

## Нативная QA Windows без Python / Native Windows QA

Распакуйте комплект целиком. Запустите `Cellseed-QA.exe` из PowerShell или cmd в папке комплекта. Программа работает только с соседними заранее перечисленными тестовыми EXE и собственными синтетическими ELF. Не принимает произвольных команд, аргументов или путей к играм; не обращается к сети. Проверяются ожидаемые коды **и содержимое логов**, включая отрицательные проверки, где корректный результат — код 1 с определённой причиной остановки. Для каждого дочернего процесса установлен таймаут 120 секунд; таймаут не считается успешным. В `qa-logs/run-<...>/summary.txt` записывается сводка; каждому запуску выделяется новая директория, все предшествующие логи сохраняются.

Код 0 означает выполнение всех **270** перечисленных QA-кейсов, 1 — несовпадение или сбой кейса, 2 — ошибка самого стенда. Для запуска ничего не устанавливается, Python не нужен. Сам GUI, реальная GPU и игровые FPS этими тестами не проверяются.

`tools/qa_cases_044.hpp` — фиксированный список кейсов с ожидаемыми кодами и маркерами. `tools/build_044.py` явно перечисляет тестовые программы и генераторы ELF, `tools/package_044.py` использует тот же список для комплектации. Для новых кейсов обновляйте список вместе со сборкой; произвольные файлы в `qa/` не запускаются и не упаковываются.

## Scope: inherited and new QA cases

Сохранены **260** прежних QA-кейсов 0.43 без удаления или снижения критериев проверки. Добавлены 10:

- PPU VMX alignment masks (LVSL/LVSR): 65 536 проверок полного архитектурного состояния, включая 32 768 reserved и отсутствие обращения к guest memory.
- Headless flip: 28 979 assertions, 8 собственных fixtures, проверенные local target color/Z/padding, flip WAITING, явный host-side headless latch, DONE, front-buffer id=3 и rollback недопустимых flip/state. Positive guest завершает 1 100 инструкций, 6 imports, exit0; вывод в host окно и timing отсутствуют. Отдельный headless_flip_tests EXE линкует bounded software renderer, default CLI его не линкует.
- PPU thread pair: четыре группы Python test suite перенесены в восемь независимых portable C++ observer CLI QA cases на четырёх собственных ELF. Успешный create/blocked join/worker exit/reap (97 инструкций, parent55/worker42, id0x1000002, join0x47, shared0x2468, освобождённый stack) одинаков при default slice, 1, 7 и 19. Detached и bad descriptor отклоняются без создания; budget70 и worker fault81 сохраняют blocked join, live stack и первоначальный join output. Для этих восьми cases сравнивается полный вывод из двух строк (CRLF/LF нормализуются), без допуска лишних строк. Это отдельный ограниченный fixture observer с двумя реальными PPU contexts, не общий scheduler или новая поддержка потоков стандартным CLI.
- Внешняя оригинальная LINES диагностическая область остаётся отдельной optional host/capture проверкой; коммерческие ELF, оригинальные captures, SDK и host Vulkan binaries в portable QA не входят.

Ранее проверенные RSX resource, idle context, mapped FIFO, GCM first-segment, virtual video, display setup, callback registry, sysutil pending, flip waiting/append и large TTY остаются отдельными ограниченными моделями с прежними opt-in gates. Fragment-binding, surface-state, clear-state, primitive-state и point-bridge имеют отдельные opt-in gates. Clear-state выполняет только проверенный ограниченный transactional memory clear; primitive-state хранит raw state, не исполняет draw. Vertex-arrays profile хранит проверенные локальные descriptors, не читает вершины и не исполняет draw. Shader-parameters profile хранит raw shader masks, timeout, constant load/upload без исполнения vertex program или renderer. Transform-state profile хранит raw transform-program upload/load/start без исполнения vertex program. Raster-state profile хранит и транзакционно принимает допустимые raw state registers; он **не исполняет** draw/clear/flip, не подаёт кадры на renderer и не моделирует IRQ. Отдельные authored-matrix и CPU-Vulkan published primitive scopes (см. [RSX-PUBLISHED-ORDERED13-041](RSX-PUBLISHED-ORDERED13-041.md), [RSX-PUBLISHED-SMOOTH-LOOP-040](RSX-PUBLISHED-SMOOTH-LOOP-040.md), [RSX-PUBLISHED-POLYGON-EDGES-038](RSX-PUBLISHED-POLYGON-EDGES-038.md)) требуют других инструментов и неизменённых диагностических captures; такие captures не входят в этот комплект. QA не использует внешние диагностические memory captures или коммерческие игры.

## Воспроизводимая упаковка / Reproducible packaging

```sh
python3 -B tools/package_044.py --out ../delivery-042 --windows-build build-044
python3 -B tools/test_package_044.py
```

Для архива только с исходниками не передавайте `--windows-build`. Выходная папка должна быть новой и располагаться вне дерева исходников; существующие архивы не перезаписываются. Windows-комплект собирается только из явного перечня файлов; все EXE проверяются как Windows x64 PE32+. Каждый разрешённый синтетический ELF (включая fragment/surface/clear/primitive state и event-immediate/timed/point-bridge) и оба binary replay fixture повторно генерируются нашими фиксированными генераторами в изолированном временном каталоге и сравниваются побайтно с комплектуемыми файлами: одного корректного ELF заголовка недостаточно, подменённый внешний ELF или capture будет отклонён. Source ZIP включает `README.md`, `README.ru.md`, `CHANGELOG.md` и собственные исходники `rsx-matrix-draw-reference`, не включает сборочные директории, кэши, внешние или собственные сгенерированные ELF, промежуточные архивы и логи.

Фиксированный порядок, время и права обеспечивают одинаковые ZIP при одинаковом содержимом. Если ZIP_STORED превысил бы 20 МиБ, применяется ZIP_DEFLATED level 9 (воспроизводим в одной версии zlib); превышение 20 МиБ после компрессии считается ошибкой. Проверяются SHA-256 всех записанных членов и CRC. В каждом архиве `SHA256SUMS.txt` перечисляет SHA-256 всех входящих файлов (кроме себя); в папке релиза отдельный `SHA256SUMS.txt` содержит SHA-256 ZIP-файлов.

Сборка и cross-build не доказывают нативное исполнение: выводы Linux и результаты Windows подписываются раздельно. Игрового кадра или FPS God of War III пока нет.
