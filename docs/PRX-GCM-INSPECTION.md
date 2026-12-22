# Графический primitives.ppu.elf: что проверяет этот этап

Публичный [RPCS3/ps3autotests primitives](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/primitives), неизменённый plaintext ELF SHA-256 `ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b`. Это отдельная внешняя программа, не God of War III.

**Реализован запрос размеров режима, а не работающий дисплей.** `cellSysutil:0xe558748d` принимает целый 32-битный ID и guest pointer на две big-endian u16 (width, height). Для восьми обычных 2D ID из [первичного заголовка PSL1GHT](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/sysutil/video.h) возвращаются: 1=1920×1080, 2=1280×720, 4=720×480, 5=720×576, 10=1600×1080, 11=1440×1080, 12=1280×1080, 13=960×1080. [Таблица экспортов](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/sprx/libsysutil/exports.h) подтверждает NID, [независимая реализация RPCS3](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellVideoOut.cpp) — соответствия размеров и момент записи выходной структуры; [коды ошибок](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellVideoOut.h). Запрос не обещает, что данный дисплей подключён, что режим доступен или что настроен видеовыход.

Гостевая структура должна целиком занимать 4 доступных для записи байта, с выравниванием 2, а не 4. При успехе выполняется одна запись, r3=0. Null output и явно отсутствующие ID 0/3 дают signed `CELL_VIDEO_OUT_ERROR_ILLEGAL_PARAMETER` (0x8002b222). Известные и потенциальные расширенные ID вне этого профиля, включая 3D, дают `model-limit`, а не выдуманную ошибку аппаратуры. Для поддержанного ID неверный ненулевой, неполный, недоступный или нечётный указатель даёт `memory-fault` без изменения памяти. Допустим гостевой heap или записываемый PT_LOAD; в интегрированном ELF-профиле также гостевой стек.

**_cellGcmInitBody остаётся неподдержанным.** При настоящем импорте `cellGcmSys:0x15bae46b` сохраняются четыре неизменённых регистра аргументов: адрес guest-ячейки для указателя на контекст, размер командного буфера, размер IO-буфера и его guest EA. Наблюдатель проверяет доступность 4-байтовой ячейки, арифметику диапазона в 32-битовом пространстве, выравнивание адреса/размера на 1 МиБ, отношение размеров и доступность всего окна для чтения/записи. Это свойства диапазонов, а не полный валидатор GCM. Он не читает содержимое команд, не создаёт mapping/очередь/контекст, не запускает callback, GPU и host-файл; никаких гостевых байтов или кодов возврата не меняет. Диагностический `stop=unhandled-import` сохраняется даже при всех единичных флагах, функция не считается поддержанной. [PSL1GHT экспорт GCM](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/sprx/libgcm_sys/exports.h), [описание операций и параметров в первичном коде RPCS3](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp): для полноценного init требуются, среди прочего, локальная память, IO mappings, настоящий RSX context и FIFO. Даже правильная запись guest-адреса без этих служб была бы ложным успехом.

## Как повторить

~~~sh
make -j4 test-prx-video-query
python3 tools/make_video_query_fixture.py build/video.elf
./build/cellseed --lv2-imports build/video.elf
python3 tools/make_video_query_fixture.py build/gcm-check.elf --mode gcm
./build/cellseed --lv2-imports build/gcm-check.elf  # ожидаемо: unhandled-import
python3 tests/optional/primitives_imports.py /path/primitives.ppu.elf
~~~

Собственный полноценный FStub-гость: 9 запросов, 284 инструкции, 8 верных пар размеров, сохранённый TOC и обе границы, exit 0. Отдельный одноимпортный GCM-гость: 37 инструкций, все флаги 1 для реального гостевого размещения 0x30000000/1 МиБ, ни успеха, ни созданного контекста. C++-тесты проверяют также переполнение, пограничные интервалы, RX, устаревшие указатели, отсутствие частичной записи и модульную изоляцию.

`tests/optional/primitives_video_route.cpp` линкуется с объектами интегрированного профиля CELL_LV2 v4/TLS/args/page. В режиме `--isolated-resolution` он исполняет 2653 инструкции неизменённого оригинала от реального старта до .main, затем **явно переходит** к оригинальному BL `0x11648`, задав входные id=2 и guest-адрес структуры. Оригинальный FStub 0x1fd60 и caller restore возвращаются к 0x11650 за 12 гостевых инструкций; BE 05 00 02 d0 по 0xd0100e02, соседние данные, SP и TOC сохранены. Это не естественный вызов initDisplay. Второй режим `--natural` только наблюдает PC/регистры и не меняет состояние гостя после первоначального ABI.

## Все 31 импорта и исходная последовательность вызовов

Имена ниже — символы самого ELF, а не догадки по номеру. Необязательный верификатор сверяет SHA, связывает каждый NID с соответствующим значением FStub и его ELF function symbol; для шести прямых BL проверяет фактически закодированные смещения. Ни один импорт от самого факта присутствия не считается исполненным.

**cellGcmSys** (14): `0x15bae46b _cellGcmInitBody`, `0x21397818 _cellGcmSetFlipCommand`, `0x21ac3697 cellGcmAddressToOffset`, `0x3a33c1fd _cellGcmFunc15`, `0x4ae8d215 cellGcmSetFlipMode`, `0x5e2ee0f0 cellGcmGetDefaultCommandWordSize`, `0x72a577ce cellGcmGetFlipStatus`, `0x8cdf8c70 cellGcmGetDefaultSegmentWordSize`, `0x9ba451e4 cellGcmSetDefaultFifoSize`, `0xa53d12ae cellGcmSetDisplayBuffer`, `0xa547adde cellGcmGetControlRegister`, `0xb2e761d4 cellGcmResetFlipStatus`, `0xd8f88e1a _cellGcmSetFlipCommandWithWaitLabel`, `0xe315a0b2 cellGcmGetConfiguration`.

**cellSysutil** (5): `0x0bae8772 cellVideoOutConfigure`, `0x189a74da cellSysutilCheckCallback`, `0x887572d5 cellVideoOutGetState`, `0x9d98afa0 cellSysutilRegisterCallback`, `0xe558748d cellVideoOutGetResolution`.

**sysPrxForUser** (12): `0x1573dc3f sys_lwmutex_lock`, `0x1bc200f4 sys_lwmutex_unlock`, `0x2c847572 _sys_process_atexitspawn`, `0x2f85c0ef sys_lwmutex_create`, `0x350d454e sys_ppu_thread_get_id`, `0x42b23552 sys_prx_register_library`, `0x744680a2 sys_initialize_tls`, `0x8461e528 sys_time_get_system_time`, `0x96328741 _sys_process_at_Exitspawn`, `0xa2c7ba64 sys_prx_exitspawn_with_level`, `0xc3476d0c sys_lwmutex_destroy`, `0xe6f2c1e7 sys_process_exit`.

Статический путь: main вызывает memalign(1 МиБ, 1 МиБ) в 0x12878. На ненулевом результате 0x128e4 вызывает .cellGcmInit; из неё 0x13d64 ведёт к оригинальному FStub _cellGcmInitBody 0x1fb20. Только на его успешном завершении main в 0x12944 вызывает initDisplay. Там первым идёт cellVideoOutGetState (0x115cc), затем cellVideoOutGetResolution (0x11648). Обработчик запроса размеров этот порядок не обходит.


[Заголовок PSL1GHT rsx/rsx.h](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/rsx.h) также непосредственно документирует необходимость выделенного гостевого IO-буфера и его выравнивание на 1 МиБ.

**Снимок естественного выполнения при выпуске патча:** на объединённой сборке с корректным исходным r12, SRAWI, RLDICR, DIVWU и MULLW — 31 слот, из них 11 с доступным хотя бы при выполнении условий обработчиком. Включает условный, неиспользованный здесь sysProcessExit. Внешний графический ELF всё ещё остановился на инструкции 3574 в malloc, PC 0x19aa4, слово 0x7d295030 (SLW), 19 импортов, TTY пуст, GCM init ещё не вызван. Никакого естественного дисплейного запроса или кадра в этом прогоне нет. В той же сборке неизменённый basic вывел свои 13 байт канала 0 и остановился на 988 (#4158 в профиле с r12=1 МиБ). Эти проверки не используют прошивку или защищённые игры.

**Интеграция 0.20 со SLW/SRW:** неизменённый primitives действительно дошёл до описанного FStub после 3917 инструкций; 23 вызова импортов, GCM не реализован. Выходной указатель не изменён. Снимок арены и вывод воспроизводятся по [ENTRY-PAGE](ENTRY-PAGE.md). Предыдущая остановка на SLW относится к более ранней ветке.
