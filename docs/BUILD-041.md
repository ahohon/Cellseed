# Cellseed 0.41: сборка, QA и упаковка / Build and release QA

Выполняйте команды в корне исходников. Скрипты не скачивают и не устанавливают компилятор, библиотеки, внешние программы или игры. Нужны Python 3.9+ и C++20; для Windows x64 под Linux — локально установленный Zig. Исходный архив не включает сторонние ELF, исполняемые файлы, SDK или ключи.

## Сборка / Build

```sh
python3 -B tools/build_041.py --qa --run-qa -j 3
# Windows x64 cross-build (никакого исполнения Windows-бинарников на Linux):
python3 -B tools/build_041.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
# Дополнительно полный native developer suite:
make -j3 all test
```

На Windows при наличии Python и Zig:

```powershell
python -B tools/build_041.py --cxx zig --menu --qa --run-qa -j 3
```

`--test` запускает дополнительные нативные тестовые программы, включая CPU-проверку authored RSX matrix/draw; cross-build не позволяет `--test` и `--run-qa`. В отдельной GPU- и внешней ELF-проверке нужны независимо подготовленные инструменты или входы; они намеренно не входят в этот QA.

## Нативная QA Windows без Python / Native Windows QA

Распакуйте комплект целиком. Запустите `Cellseed-QA.exe` из PowerShell или cmd в папке комплекта. Программа работает только с соседними заранее перечисленными тестовыми EXE и собственными синтетическими ELF. Не принимает произвольных команд, аргументов или путей к играм; не обращается к сети. Проверяются ожидаемые коды **и содержимое логов**, включая отрицательные проверки, где корректный результат — код 1 с определённой причиной остановки. Для каждого дочернего процесса установлен таймаут 120 секунд; таймаут не считается успешным. В `qa-logs/run-<...>/summary.txt` записывается сводка; каждому запуску выделяется новая директория, все предшествующие логи сохраняются.

Код 0 означает выполнение всех **244** перечисленных QA-кейсов, 1 — несовпадение или сбой кейса, 2 — ошибка самого стенда. Для запуска ничего не устанавливается, Python не нужен. Сам GUI, реальная GPU и игровые FPS этими тестами не проверяются.

`tools/qa_cases_041.hpp` — фиксированный список кейсов с ожидаемыми кодами и маркерами. `tools/build_041.py` явно перечисляет тестовые программы и генераторы ELF, `tools/package_041.py` использует тот же список для комплектации. Для новых кейсов обновляйте список вместе со сборкой; произвольные файлы в `qa/` не запускаются и не упаковываются.

## Scope: inherited and new QA cases

Сохранены **171** прежний QA-кейс 0.37 без удаления или снижения критериев проверки. Добавлены 73 (объединённые 0.38–0.41):

- PPU VMX fused arithmetic: 65 540 полных проверок архитектурного состояния с IEEE FMA oracle и NJ pre-round tininess.
- Fragment binding: raw address, local offset и control; позитивный guest, старый vertex-arrays gate и 12 отрицательных fixtures, включая missing-address. C++ 212 assertions/13 cases. Не исполняет FP.
- Surface state: guest 64×32, 11 packets/21 writes и независимые color/depth span=8192, проверка всех пяти bindings, промежуточный dma-only positive (complete=0), старый fragment gate и 18 отрицательных fixtures. C++ 576 assertions/20 cases. Не рендерит.
- Clear state: guest 4×4, 6 packets/7 writes, три операции (20 color and 24 depth pixels); старый surface gate и 12 отрицательных fixtures, в том числе first-publication rollback, no-color, no-surface. C++ 969 pixel assertions/13 cases, включая transactional rollback и неизменность памяти. Не исполняет draw/flip.
- Primitive state: 12 packets/45 writes, четыре cache invalidations, точные point size, line width, smooth/stipple, polygon modes и 32 stipple words; старый clear gate и 13 отрицательных fixtures. C++ 629 assertions/14 cases. Не исполняет BEGIN/DRAW/FLIP.
- Для всех GCM CLI проверяются точные stop PC/opcode/retired, expected exit, FIFO counters/PUT/GET, все выводимые raw state/binding registers и staged rollback groups; отрицательные публикации должны сохранить ранее принятые состояния и не выдавать гостевой exit.
- LV2 event-immediate: 258 C++ cases (AND/OR, clear, trywait, rollback) и три прямых CLI: immediate success (waits=2 trywaits=1 busy=1), blocked model-limit без изменения flag (pattern=0x5, waits=0), старый event-flags raw85 gate. Не моделирует ожидание с планировщиком, чужие IPC или потоки.

Ранее проверенные RSX resource, idle context, mapped FIFO, GCM first-segment, virtual video, display setup, callback registry, sysutil pending, flip waiting/append и large TTY остаются отдельными ограниченными моделями с прежними opt-in gates. Fragment-binding, surface-state, clear-state и primitive-state имеют отдельные opt-in gates. Clear-state выполняет только проверенный ограниченный transactional memory clear; primitive-state хранит raw state, не исполняет draw. Vertex-arrays profile хранит проверенные локальные descriptors, не читает вершины и не исполняет draw. Shader-parameters profile хранит raw shader masks, timeout, constant load/upload без исполнения vertex program или renderer. Transform-state profile хранит raw transform-program upload/load/start без исполнения vertex program. Raster-state profile хранит и транзакционно принимает допустимые raw state registers; он **не исполняет** draw/clear/flip, не подаёт кадры на renderer и не моделирует IRQ. Отдельные authored-matrix и CPU-Vulkan published primitive scopes (см. [RSX-PUBLISHED-ORDERED13-041](RSX-PUBLISHED-ORDERED13-041.md), [RSX-PUBLISHED-SMOOTH-LOOP-040](RSX-PUBLISHED-SMOOTH-LOOP-040.md), [RSX-PUBLISHED-POLYGON-EDGES-038](RSX-PUBLISHED-POLYGON-EDGES-038.md)) требуют других инструментов и неизменённых диагностических captures; такие captures не входят в этот комплект. QA не использует внешние диагностические memory captures или коммерческие игры.

## Воспроизводимая упаковка / Reproducible packaging

```sh
python3 -B tools/package_041.py --out ../delivery-041 --windows-build build-041
python3 -B tools/test_package_041.py
```

Для архива только с исходниками не передавайте `--windows-build`. Выходная папка должна быть новой и располагаться вне дерева исходников; существующие архивы не перезаписываются. Windows-комплект собирается только из явного перечня файлов; все EXE проверяются как Windows x64 PE32+. Каждый разрешённый синтетический ELF (включая fragment/surface/clear/primitive state и event-immediate) и оба binary replay fixture повторно генерируются нашими фиксированными генераторами в изолированном временном каталоге и сравниваются побайтно с комплектуемыми файлами: одного корректного ELF заголовка недостаточно, подменённый внешний ELF или capture будет отклонён. Source ZIP включает `README.md`, `README.ru.md`, `CHANGELOG.md` и собственные исходники `rsx-matrix-draw-reference`, не включает сборочные директории, кэши, внешние или собственные сгенерированные ELF, промежуточные архивы и логи.

Фиксированный порядок, время и права обеспечивают одинаковые ZIP при одинаковом содержимом. Если ZIP_STORED превысил бы 20 МиБ, применяется ZIP_DEFLATED level 9 (воспроизводим в одной версии zlib); превышение 20 МиБ после компрессии считается ошибкой. Проверяются SHA-256 всех записанных членов и CRC. В каждом архиве `SHA256SUMS.txt` перечисляет SHA-256 всех входящих файлов (кроме себя); в папке релиза отдельный `SHA256SUMS.txt` содержит SHA-256 ZIP-файлов.

Сборка и cross-build не доказывают нативное исполнение: выводы Linux и результаты Windows подписываются раздельно. Игрового кадра или FPS God of War III пока нет.
