# Cellseed 0.36: сборка, QA и упаковка / Build and release QA

Выполняйте команды в корне исходников. Скрипты не скачивают и не устанавливают компилятор, библиотеки, внешние программы или игры. Нужны Python 3.9+ и C++20; для Windows x64 под Linux — локально установленный Zig. Исходный архив не включает сторонние ELF, исполняемые файлы, SDK или ключи.

## Сборка / Build

```sh
python3 -B tools/build_036.py --qa --run-qa -j 3
# Windows x64 cross-build (никакого исполнения Windows-бинарников на Linux):
python3 -B tools/build_036.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
# Дополнительно полный native developer suite:
make -j3 all test
```

На Windows при наличии Python и Zig:

```powershell
python -B tools/build_036.py --cxx zig --menu --qa --run-qa -j 3
```

`--test` запускает дополнительные нативные тестовые программы, включая CPU-проверку authored RSX matrix/draw; cross-build не позволяет `--test` и `--run-qa`. В отдельной GPU- и внешней ELF-проверке нужны независимо подготовленные инструменты или входы; они намеренно не входят в этот QA.

## Нативная QA Windows без Python / Native Windows QA

Распакуйте комплект целиком. Запустите `Cellseed-QA.exe` из PowerShell или cmd в папке комплекта. Программа работает только с соседними заранее перечисленными тестовыми EXE и собственными синтетическими ELF. Не принимает произвольных команд, аргументов или путей к играм; не обращается к сети. Проверяются ожидаемые коды **и содержимое логов**, включая отрицательные проверки, где корректный результат — код 1 с определённой причиной остановки. Для каждого дочернего процесса установлен таймаут 120 секунд; таймаут не считается успешным. В `qa-logs/run-<...>/summary.txt` записывается сводка; каждому запуску выделяется новая директория, все предшествующие логи сохраняются.

Код 0 означает выполнение всех **147** перечисленных QA-кейсов, 1 — несовпадение или сбой кейса, 2 — ошибка самого стенда. Для запуска ничего не устанавливается, Python не нужен. Сам GUI, реальная GPU и игровые FPS этими тестами не проверяются.

`tools/qa_cases_036.hpp` — фиксированный список кейсов с ожидаемыми кодами и маркерами. `tools/build_036.py` явно перечисляет тестовые программы и генераторы ELF, `tools/package_036.py` использует тот же список для комплектации. Для новых кейсов обновляйте список вместе со сборкой; произвольные файлы в `qa/` не запускаются и не упаковываются.

## Scope: inherited and new QA cases

Сохранены **132** прежних QA-кейса 0.35 без удаления или снижения критериев проверки. Добавлены 15:

- Shader parameters: собственный компактный guest публикует семь parameter packets, 21 запись, четыре загруженные константы, два transform packets и одну запись raster color-mask, NOP и SET_REF, после чего успешно завершает работу. Проверяются точные counters, input/output masks, requested timeout, constant-load cursor, сохранённый transform state и отсутствие renderer/frame. Старый профиль transform-state отказывает на той же публикации без принятия пакетов (PUT=0x10a4, GET=0x1000), не выдавая shader-parameter state.
- Двенадцать отрицательных shader fixtures: draw, flip, bad input/output masks, bad timeout, bad constant-load, overflow, partial, excessive method range, nonincrement, truncated, missing load. Проверяются точные stop PC/opcode/retired, rejection IO/header/method/value, counters, сохранность committed raster/transform/parameter state и GET и отсутствие guest exit; в missing-load не принимается ни одной константы. Проверяются все три staged counter groups и committed=0.
- Независимая C++ проверка 6 260 assertions/13 cases: все 468 позиции памяти констант, точные записанные слова (включая raw signed-zero и NaN payload), перезапись, сохранность GET/REF, соседнего transform state и counters, атомарность невалидной партии.

Ранее проверенные RSX resource, idle context, mapped FIFO, GCM first-segment, virtual video, display setup, callback registry, sysutil pending, flip waiting/append и large TTY остаются отдельными ограниченными моделями с прежними opt-in gates. Shader-parameters profile хранит raw shader masks, timeout, constant load/upload без исполнения vertex program или renderer. Transform-state profile хранит raw transform-program upload/load/start без исполнения vertex program. Raster-state profile хранит и транзакционно принимает допустимые raw state registers; он **не исполняет** draw/clear/flip, не подаёт кадры на renderer и не моделирует IRQ. Отдельные authored-matrix и CPU-Vulkan POINTS/triangle/line/quad scopes (см. [RSX-PUBLISHED-QUADS-036](RSX-PUBLISHED-QUADS-036.md)) требуют других инструментов и неизменённых диагностических captures; такие captures не входят в этот комплект. QA не использует внешние диагностические memory captures или коммерческие игры.

## Воспроизводимая упаковка / Reproducible packaging

```sh
python3 -B tools/package_036.py --out ../delivery-036 --windows-build build-036
python3 -B tools/test_package_036.py
```

Для архива только с исходниками не передавайте `--windows-build`. Выходная папка должна быть новой и располагаться вне дерева исходников; существующие архивы не перезаписываются. Windows-комплект собирается только из явного перечня файлов; все EXE проверяются как Windows x64 PE32+. Каждый разрешённый синтетический ELF и оба binary replay fixture повторно генерируются нашими фиксированными генераторами в изолированном временном каталоге и сравниваются побайтно с комплектуемыми файлами: одного корректного ELF заголовка недостаточно, подменённый внешний ELF или capture будет отклонён. Source ZIP включает `README.md`, `README.ru.md`, `CHANGELOG.md` и собственные исходники `rsx-matrix-draw-reference`, не включает сборочные директории, кэши, внешние или собственные сгенерированные ELF, промежуточные архивы и логи.

Фиксированный порядок, время и права обеспечивают одинаковые ZIP при одинаковом содержимом. Если ZIP_STORED превысил бы 20 МиБ, применяется ZIP_DEFLATED level 9 (воспроизводим в одной версии zlib); превышение 20 МиБ после компрессии считается ошибкой. Проверяются SHA-256 всех записанных членов и CRC. В каждом архиве `SHA256SUMS.txt` перечисляет SHA-256 всех входящих файлов (кроме себя); в папке релиза отдельный `SHA256SUMS.txt` содержит SHA-256 ZIP-файлов.

Сборка и cross-build не доказывают нативное исполнение: выводы Linux и результаты Windows подписываются раздельно. Игрового кадра или FPS God of War III пока нет.
