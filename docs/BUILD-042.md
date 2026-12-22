# Cellseed 0.42: сборка, QA и упаковка / Build and release QA

Выполняйте команды в корне исходников. Скрипты не скачивают и не устанавливают компилятор, библиотеки, внешние программы или игры. Нужны Python 3.9+ и C++20; для Windows x64 под Linux — локально установленный Zig. Исходный архив не включает сторонние ELF, исполняемые файлы, SDK или ключи.

## Сборка / Build

```sh
python3 -B tools/build_042.py --qa --run-qa -j 3
# Windows x64 cross-build (никакого исполнения Windows-бинарников на Linux):
python3 -B tools/build_042.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
# Дополнительно полный native developer suite:
make -j3 all test
```

На Windows при наличии Python и Zig:

```powershell
python -B tools/build_042.py --cxx zig --menu --qa --run-qa -j 3
```

`--test` запускает дополнительные нативные тестовые программы, включая CPU-проверку authored RSX matrix/draw; cross-build не позволяет `--test` и `--run-qa`. В отдельной GPU- и внешней ELF-проверке нужны независимо подготовленные инструменты или входы; они намеренно не входят в этот QA.

## Нативная QA Windows без Python / Native Windows QA

Распакуйте комплект целиком. Запустите `Cellseed-QA.exe` из PowerShell или cmd в папке комплекта. Программа работает только с соседними заранее перечисленными тестовыми EXE и собственными синтетическими ELF. Не принимает произвольных команд, аргументов или путей к играм; не обращается к сети. Проверяются ожидаемые коды **и содержимое логов**, включая отрицательные проверки, где корректный результат — код 1 с определённой причиной остановки. Для каждого дочернего процесса установлен таймаут 120 секунд; таймаут не считается успешным. В `qa-logs/run-<...>/summary.txt` записывается сводка; каждому запуску выделяется новая директория, все предшествующие логи сохраняются.

Код 0 означает выполнение всех **255** перечисленных QA-кейсов, 1 — несовпадение или сбой кейса, 2 — ошибка самого стенда. Для запуска ничего не устанавливается, Python не нужен. Сам GUI, реальная GPU и игровые FPS этими тестами не проверяются.

`tools/qa_cases_042.hpp` — фиксированный список кейсов с ожидаемыми кодами и маркерами. `tools/build_042.py` явно перечисляет тестовые программы и генераторы ELF, `tools/package_042.py` использует тот же список для комплектации. Для новых кейсов обновляйте список вместе со сборкой; произвольные файлы в `qa/` не запускаются и не упаковываются.

## Scope: inherited and new QA cases

Сохранены **244** прежних QA-кейса 0.41 без удаления или снижения критериев проверки. Добавлены 11:

- PPU VMX layout/shift: 45 056 полных проверок архитектурного состояния, включая 2 048 reserved и 2 732 явных model-limit.
- LV2 timed event flag: 25 C++ cases (deadline, no early wake, rollback) и три собственных CLI: positive timeout (45 инструкций, virtual_us=1), boundary budget=16 с timer-wait и wait_until_us=1, infinite wait как model-limit с неизменным pattern=0x5. Проверяется точный stop/PC/opcode/retired, counters и отсутствие раннего пробуждения. Это виртуальные ожидаемые таймеры, а не работа полноценного scheduler.
- Point bridge adapter-free test: 13 326 assertions, включая malformed topology/count/index-wrap/no-end, invalid preceding flip/draw, alias и явный отказ callback. У невозможного диапазона индексов callback не вызывается, FIFO GET/REF и guest color/depth/padding остаются неизменными. Три CLI cases: default no renderer, та же default граница malformed index-wrap и прежний primitive-state gate; без установленного renderer все три останавливаются без commit. Отказ default CLI сам по себе не доказывает проверку диапазона индексов; её проверяет отдельный spy test.
- Owned software POINTS adapter test: 17 767 assertions, отдельно скомпонованный adapter, собственный guest 882 инструкций, 2 imports, 1 accepted draw, точные 36 point pixels / 220 clear pixels, полная проверка Z/padding, отказ bad-shader и rollback corrupt padding. Это ограниченный синтетический guest memory draw, не видимый игровой кадр.
- Независимая C++ software POINTS проверка не линкует emulator core: три точных color/depth/padding oracles, 20 unsupported inputs reject unchanged, 51 assertions. Включает unsupported first-index, malformed attributes, late invalid vertex и проверку атомарности.

**Default CLI не линкует software renderer**: build_042.py выделяет adapter и VP objects только для двух названных тестовых EXE, а point_bridge_tests остаётся adapter-free. В обычном CLI не появляется новый renderer, автоматическая отрисовка или настоящее окно игры.

Ранее проверенные RSX resource, idle context, mapped FIFO, GCM first-segment, virtual video, display setup, callback registry, sysutil pending, flip waiting/append и large TTY остаются отдельными ограниченными моделями с прежними opt-in gates. Fragment-binding, surface-state, clear-state, primitive-state и point-bridge имеют отдельные opt-in gates. Clear-state выполняет только проверенный ограниченный transactional memory clear; primitive-state хранит raw state, не исполняет draw. Vertex-arrays profile хранит проверенные локальные descriptors, не читает вершины и не исполняет draw. Shader-parameters profile хранит raw shader masks, timeout, constant load/upload без исполнения vertex program или renderer. Transform-state profile хранит raw transform-program upload/load/start без исполнения vertex program. Raster-state profile хранит и транзакционно принимает допустимые raw state registers; он **не исполняет** draw/clear/flip, не подаёт кадры на renderer и не моделирует IRQ. Отдельные authored-matrix и CPU-Vulkan published primitive scopes (см. [RSX-PUBLISHED-ORDERED13-041](RSX-PUBLISHED-ORDERED13-041.md), [RSX-PUBLISHED-SMOOTH-LOOP-040](RSX-PUBLISHED-SMOOTH-LOOP-040.md), [RSX-PUBLISHED-POLYGON-EDGES-038](RSX-PUBLISHED-POLYGON-EDGES-038.md)) требуют других инструментов и неизменённых диагностических captures; такие captures не входят в этот комплект. QA не использует внешние диагностические memory captures или коммерческие игры.

## Воспроизводимая упаковка / Reproducible packaging

```sh
python3 -B tools/package_042.py --out ../delivery-042 --windows-build build-042
python3 -B tools/test_package_042.py
```

Для архива только с исходниками не передавайте `--windows-build`. Выходная папка должна быть новой и располагаться вне дерева исходников; существующие архивы не перезаписываются. Windows-комплект собирается только из явного перечня файлов; все EXE проверяются как Windows x64 PE32+. Каждый разрешённый синтетический ELF (включая fragment/surface/clear/primitive state и event-immediate/timed/point-bridge) и оба binary replay fixture повторно генерируются нашими фиксированными генераторами в изолированном временном каталоге и сравниваются побайтно с комплектуемыми файлами: одного корректного ELF заголовка недостаточно, подменённый внешний ELF или capture будет отклонён. Source ZIP включает `README.md`, `README.ru.md`, `CHANGELOG.md` и собственные исходники `rsx-matrix-draw-reference`, не включает сборочные директории, кэши, внешние или собственные сгенерированные ELF, промежуточные архивы и логи.

Фиксированный порядок, время и права обеспечивают одинаковые ZIP при одинаковом содержимом. Если ZIP_STORED превысил бы 20 МиБ, применяется ZIP_DEFLATED level 9 (воспроизводим в одной версии zlib); превышение 20 МиБ после компрессии считается ошибкой. Проверяются SHA-256 всех записанных членов и CRC. В каждом архиве `SHA256SUMS.txt` перечисляет SHA-256 всех входящих файлов (кроме себя); в папке релиза отдельный `SHA256SUMS.txt` содержит SHA-256 ZIP-файлов.

Сборка и cross-build не доказывают нативное исполнение: выводы Linux и результаты Windows подписываются раздельно. Игрового кадра или FPS God of War III пока нет.
