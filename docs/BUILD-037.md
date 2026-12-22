# Cellseed 0.37: сборка, QA и упаковка / Build and release QA

Выполняйте команды в корне исходников. Скрипты не скачивают и не устанавливают компилятор, библиотеки, внешние программы или игры. Нужны Python 3.9+ и C++20; для Windows x64 под Linux — локально установленный Zig. Исходный архив не включает сторонние ELF, исполняемые файлы, SDK или ключи.

## Сборка / Build

```sh
python3 -B tools/build_037.py --qa --run-qa -j 3
# Windows x64 cross-build (никакого исполнения Windows-бинарников на Linux):
python3 -B tools/build_037.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
# Дополнительно полный native developer suite:
make -j3 all test
```

На Windows при наличии Python и Zig:

```powershell
python -B tools/build_037.py --cxx zig --menu --qa --run-qa -j 3
```

`--test` запускает дополнительные нативные тестовые программы, включая CPU-проверку authored RSX matrix/draw; cross-build не позволяет `--test` и `--run-qa`. В отдельной GPU- и внешней ELF-проверке нужны независимо подготовленные инструменты или входы; они намеренно не входят в этот QA.

## Нативная QA Windows без Python / Native Windows QA

Распакуйте комплект целиком. Запустите `Cellseed-QA.exe` из PowerShell или cmd в папке комплекта. Программа работает только с соседними заранее перечисленными тестовыми EXE и собственными синтетическими ELF. Не принимает произвольных команд, аргументов или путей к играм; не обращается к сети. Проверяются ожидаемые коды **и содержимое логов**, включая отрицательные проверки, где корректный результат — код 1 с определённой причиной остановки. Для каждого дочернего процесса установлен таймаут 120 секунд; таймаут не считается успешным. В `qa-logs/run-<...>/summary.txt` записывается сводка; каждому запуску выделяется новая директория, все предшествующие логи сохраняются.

Код 0 означает выполнение всех **171** перечисленных QA-кейсов, 1 — несовпадение или сбой кейса, 2 — ошибка самого стенда. Для запуска ничего не устанавливается, Python не нужен. Сам GUI, реальная GPU и игровые FPS этими тестами не проверяются.

`tools/qa_cases_037.hpp` — фиксированный список кейсов с ожидаемыми кодами и маркерами. `tools/build_037.py` явно перечисляет тестовые программы и генераторы ELF, `tools/package_037.py` использует тот же список для комплектации. Для новых кейсов обновляйте список вместе со сборкой; произвольные файлы в `qa/` не запускаются и не упаковываются.

## Scope: inherited and new QA cases

Сохранены **147** прежних QA-кейсов 0.36 без удаления или снижения критериев проверки. Добавлены 24:

- PPU VMX formatting: 36 864 полных проверки состояния, включая 7 424 зарезервированных кодировки; splat, pack, select, permute, register aliases.
- Vertex arrays: собственный компактный guest публикует шесть vertex-array packets и семь записей, один parameter packet, два transform packets, raster color-mask, NOP и SET_REF, после чего успешно завершает работу. Проверяются точные counters, формат, размер элемента, stride, capacity и offset для всех четырёх настроенных атрибутов (0, 1, 3, 15), соседние state registers и отсутствие fetch/frame. Старый профиль shader-parameters отказывает без принятия пакетов (PUT=0x1070, GET=0x1000), не выдавая vertex-array state.
- Четырнадцать отрицательных vertex fixtures: draw, flip, bad type/count/stride/alignment/frequency/index span, main-memory, offset/rebind OOB, nonincrement, truncated, missing-format. Проверяются exact stop PC/opcode/retired, rejection IO/header/method/value, counters, сохранность committed raster/transform/parameter/vertex state и GET и отсутствие guest exit; в missing-format не принимается ни одной записи. Проверяются четыре staged counter groups и committed=0.
- Независимая C++ vertex-array проверка 458 assertions/15 cases: формат, границы и capacity, сохранность GET/REF, соседние state registers, атомарность невалидной партии. Старый профиль проверен отдельным CLI.
- LV2 private event flags: 5/5 C++ state cases (create/destroy/get/set/clear, invalid args, bounded IDs, process isolation and unsupported wait) и пять прямых CLI cases на собственных fixtures: lifecycle, bad-create, unimplemented wait №85, shared IPC model-limit, legacy gate №82. Проверяются точные stop PC/opcode/retired, гостевые exit codes, счётчики создания/удаления/get/set/clear и live objects, отсутствие fake wait/exit и сохранение pattern=0x5 при raw85. Нативный runner не выполняет внешние ELF.

Ранее проверенные RSX resource, idle context, mapped FIFO, GCM first-segment, virtual video, display setup, callback registry, sysutil pending, flip waiting/append и large TTY остаются отдельными ограниченными моделями с прежними opt-in gates. Vertex-arrays profile хранит проверенные локальные descriptors, не читает вершины и не исполняет draw. Shader-parameters profile хранит raw shader masks, timeout, constant load/upload без исполнения vertex program или renderer. Transform-state profile хранит raw transform-program upload/load/start без исполнения vertex program. Raster-state profile хранит и транзакционно принимает допустимые raw state registers; он **не исполняет** draw/clear/flip, не подаёт кадры на renderer и не моделирует IRQ. Отдельные authored-matrix и CPU-Vulkan POINTS/triangle/line/quad/polygon scopes (см. [RSX-PUBLISHED-POLYGONS-037](RSX-PUBLISHED-POLYGONS-037.md)) требуют других инструментов и неизменённых диагностических captures; такие captures не входят в этот комплект. QA не использует внешние диагностические memory captures или коммерческие игры.

## Воспроизводимая упаковка / Reproducible packaging

```sh
python3 -B tools/package_037.py --out ../delivery-037 --windows-build build-037
python3 -B tools/test_package_037.py
```

Для архива только с исходниками не передавайте `--windows-build`. Выходная папка должна быть новой и располагаться вне дерева исходников; существующие архивы не перезаписываются. Windows-комплект собирается только из явного перечня файлов; все EXE проверяются как Windows x64 PE32+. Каждый разрешённый синтетический ELF (включая vertex-array/event-flags) и оба binary replay fixture повторно генерируются нашими фиксированными генераторами в изолированном временном каталоге и сравниваются побайтно с комплектуемыми файлами: одного корректного ELF заголовка недостаточно, подменённый внешний ELF или capture будет отклонён. Source ZIP включает `README.md`, `README.ru.md`, `CHANGELOG.md` и собственные исходники `rsx-matrix-draw-reference`, не включает сборочные директории, кэши, внешние или собственные сгенерированные ELF, промежуточные архивы и логи.

Фиксированный порядок, время и права обеспечивают одинаковые ZIP при одинаковом содержимом. Если ZIP_STORED превысил бы 20 МиБ, применяется ZIP_DEFLATED level 9 (воспроизводим в одной версии zlib); превышение 20 МиБ после компрессии считается ошибкой. Проверяются SHA-256 всех записанных членов и CRC. В каждом архиве `SHA256SUMS.txt` перечисляет SHA-256 всех входящих файлов (кроме себя); в папке релиза отдельный `SHA256SUMS.txt` содержит SHA-256 ZIP-файлов.

Сборка и cross-build не доказывают нативное исполнение: выводы Linux и результаты Windows подписываются раздельно. Игрового кадра или FPS God of War III пока нет.
