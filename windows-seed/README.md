# Cellseed: сборка и синтетические тесты на Windows x64

**Статус:** пакет Cellseed 0.5 содержит исходники и сценарий сборки. Нативный прогон GNU GCC/Python под Windows и job GitHub Actions не подтверждены. Отдельный Windows preview остаётся от 0.4; Vulkan и GNU PowerPC-тесты в Windows workflow не входят. Выполняются тесты прототипов, не God of War III; этих тестов недостаточно для оценки игрового FPS.

## Локально

1. Установите [MSYS2 с официального сайта](https://www.msys2.org/). Откройте **MSYS2 UCRT64**, не обычный MSYS Bash, PowerShell или WSL. [Документация MSYS2 различает среды](https://www.msys2.org/docs/environments/).
2. Обновите MSYS2. Если установщик попросит закрыть терминал, откройте **UCRT64** снова и повторите обновление. См. [официальный порядок обновления](https://www.msys2.org/docs/updating/).

   ```bash
   pacman -Syu
   pacman -S --needed make diffutils mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-python
   ```

   Пакеты: [GNU Make](https://packages.msys2.org/packages/make), [UCRT64 GCC](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-gcc), [UCRT64 Python](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-python). Оболочка и GNU Make из MSYS используются для сценариев; компилирует **нативный Windows-компилятор из UCRT64**. MSYS2 — обновляемый дистрибутив: сценарий сообщает установленные версии, но не гарантирует побитово одинаковые файлы между обновлениями пакетов.

3. Распакуйте архив в короткий путь, например `C:\src\Cellseed`. В выбранной папке должны быть корневой `Makefile`, `include/cellseed/`, `rsxseed/`, `bridge-seed/`, `raster-seed/`, `rsx-draw-seed/` и `windows-seed/`:

   ```bash
   cd /c/src/Cellseed
   bash windows-seed/run-tests.sh
   ```

   Сценарий вызывает прежние цели `make test` для корневого ядра и четырёх подпроектов с кодом. Цели ядра включают проверки CPU, LV2, DMA/MFC, незашифрованного SPU ELF, кооперативного планировщика и Frametrace. Для интеграционных проверок BridgeSeed и RSXDrawSeed явно передаётся `CELLSEED=..`: исходники ядра находятся в корне архива. Временная обвязка исправляет два различия Windows при запуске существующих тестов: передаёт Python явный суффикс `.exe` и выравнивает окончания строк только в точных проверках сгенерированных логов. Ничего в исходниках не переписывается. [Поведение CreateProcessW с путём исполняемого файла](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessw).

4. После успешной сборки демонстрации можно запускать из UCRT64:

   ```bash
   ./build-ucrt/cellseed.exe --demo-ppu
   ./bridge-seed/build-ucrt/bridge-demo.exe
   ./raster-seed/build-ucrt/raster-demo.exe
   ```

   Запускайте их в той же оболочке, где `/ucrt64/bin` доступен для загрузки runtime DLL. Не переносите один EXE как автономную сборку: данный сценарий проверяет исходники и не готовит переносимый дистрибутив.

## В репозитории GitHub

Файл `windows-seed/windows-ucrt.yml` должен находиться также по пути **`.github/workflows/windows-ucrt.yml`** в корне репозитория. Если он уже на месте, копировать не нужно. Если нет, из корневого каталога после распаковки:

```bash
mkdir -p .github/workflows
cp windows-seed/windows-ucrt.yml .github/workflows/windows-ucrt.yml
```

Проверьте изменения перед коммитом. Workflow можно запустить на push, pull request или вручную на закладке Actions после добавления файла в репозиторий. Он использует GitHub-hosted `windows-2022`, нативный UCRT64 и тот же `run-tests.sh`. Установщик и checkout закреплены полными SHA; checkout не сохраняет учётные данные, кэш установщика отключён, выдан только `contents: read`, `pull_request_target` и пользовательские секреты не используются. Права на запись, регистрация релиза и загрузка любых игр не нужны. [Официальное руководство по GitHub-hosted runners](https://docs.github.com/en/actions/reference/runners/github-hosted-runners), [setup-msys2](https://github.com/msys2/setup-msys2/tree/44f5200f40cc9c28b5d3fdc83540783f92d61f5e), [checkout](https://github.com/actions/checkout/tree/d23441a48e516b6c34aea4fa41551a30e30af803), [рекомендации GitHub по безопасности Actions](https://docs.github.com/en/actions/security-for-github-actions/security-guides/security-hardening-for-github-actions).

## Что именно проверялось

- `bash -n windows-seed/run-tests.sh`, `actionlint windows-seed/windows-ucrt.yml`.
- В распакованной раскладке проекта `bash windows-seed/run-tests.sh --host-check` собирает и выполняет имеющиеся тесты под Linux; это не замена Windows job.
- Существующие цели Makefile собраны под Windows x64 с [официальным LLVM-MinGW 20261215 UCRT](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215). Для предыдущего Cellseed 0.3 были собраны 13 консольных файлов **PE32+ x86-64**: ядро, тесты CPU/LV2/DMA/MFC/SPU ELF, Frametrace smoke, исполняемые файлы и тесты RSXSeed, BridgeSeed и RasterSeed. Эти файлы на Windows не запускались. Кросс-компилятор LLVM не равнозначен запланированному нативному GCC.
