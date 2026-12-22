# LV2: узкий opt-in process-private event flag state (0.37)

```sh
cellseed --lv2-event-flags FILE [budget]
cellseed --lv2-cell-page-event-flags FILE [budget]
```

Существующие профили и GCM не изменены; новый opt-in доступен для `sys_event_flag_create` (82), `destroy` (83), `set` (87), `clear` (118), `get` (139). Второй режим выполняет компактный CELL_LV2 ABI и page-size профиль. **Нет планировщика, блокирующего wait (85), trywait (86), cancel (132), shared IPC, потоков, IRQ или уведомлений; неподдержанные системные вызовы остаются явной остановкой.**

### ABI и ограниченная модель

Первичные исходники: [таблица системных вызовов RPCS3](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp), [структура атрибутов и типы](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.h), [создание, удаление и состояние флага](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.cpp), [политики sync](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_sync.h). Это самостоятельная ограниченная реализация, не код RPCS3.

* Create: r3 — выровненный доступный для записи guest BE32 ID, r4 — выровненная читаемая целиком 32-байтная структура, r5 — точный u64 initial pattern. Поля BE: protocol u32 +0, pshared u32 +4, ipc key u64 +8, flags s32 +16, type s32 +20, opaque name 8 bytes +24. Поддержаны FIFO/priority (1/2), single/multiple waiter metadata (0x10000/0x20000), private 0x200 с наблюдавшимися нулевыми key/flags. Указатель ID может алиасить структуру: все входы читаются до записи. Неверный указатель — signed CELL_EFAULT; недействительные protocol/type/pshared — signed CELL_EINVAL; корректный shared IPC либо private key/flags вне проверенного поднабора — явный model-limit, а не ложный успех.
* Fixed state table: до 32 одновременных guest объектов с сохранёнными исходными protocol/type/name/pattern, без выделений памяти во время syscall. Идентификаторы непрозрачные, типизированные, изменяются монотонно при повторном создании (0x98000000 + generation); не утверждается совпадение конкретного ID с реальной PS3. Исчерпание внутренней квоты — model-limit; неизменны ID output и уже созданные состояния. Профиль закреплён за единственным PPU/Memory и включается только до исполнения.
* Get (139) пишет BE64 реального pattern; null output — EFAULT для действующего ID, несуществующий ID — ESRCH (действительный ненулевой выход получает 0 согласно опорному исходнику). Неисправный ненулевой pointer отклоняется без частичного изменения. Set (87) применяет побитовое OR к pattern; clear (118) применяет **AND** с переданной маской, не её дополнение. Destroy (83) освобождает именно действующий ID, повторное удаление и обращения к старому ID — ESRCH. Waiter metadata сохраняется, но никаких waiters модель не создаёт. Guest exit очищает оставшиеся приватные объекты, счётчик `reaped` отделён от явных destroys. Diagnostics выводит лишь счётчики и состояния виртуальных флагов.

### Собственные проверки

```sh
make -j3 test-event-flags
python3 tools/make_event_flags_fixture.py build/event.elf
build/cellseed --lv2-event-flags build/event.elf
```

5/5 C++ cases: state lifecycle/64-bit masks, ошибки и атомарность включая алиас, 32-объектная квота и не переиспользуемые ID, явно неподдержанные wait/trywait/cancel, изоляция. 2/2 Python CLI tests на собственных plaintext PPC64 ELF: create/get/set/clear/destroy, invalid create, отключённый профиль, unsupported wait, shared IPC rejection. Synthetic tests не запускают потоки или host files.

### Неизменённый внешний public ELF

Используются [sys_event_flag.cpp и reference output закреплённой ревизии ps3autotests](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag). Файлы не входят в пакет:

- `sys_event_flag.ppu.elf`, 93304 bytes, SHA-256 `f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4`.
- `sys_event_flag.expected`, 2790 bytes, SHA-256 `5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2`.

```sh
make -j3 all build/inspect_public_event_flags
python3 tools/verify_public_event_flags.py build/cellseed /path/sys_event_flag.ppu.elf /path/sys_event_flag.expected
```

Python pins SHA обоих входов и сравнивает обычный CLI и независимый read-only observer. Legacy 0.36 профиль останавливается на настоящем #2713, raw82 PC0x1b1b8. Opt-in профиль проходит **реальные четыре вызова create**: #2713 -> rc0, #4346 -> EFAULT null ID, #10553 -> EFAULT null attr, #16802 -> EINVAL нулевой attr. Первый вызов передаёт ID output `0xd0100d10`, attrs `0xd0100d28`, корректную приватную структуру с type multiple и initial 0; наблюдатель проверяет настоящий BE32 ID write, целостность состояния и неизменность outputs ошибок. Следующий естественный stop: raw85 `sys_event_flag_wait`, **25 053 инструкции**, PC0x1b298, opcode0x44000002. Выделен один живой флаг, нет ожиданий/сигналов. Фактически захвачено **260 / 2790 точных байтов** канала 0 (SHA-256 префикса `61cc331fcb930b21d7f4bfda1ee9c0a0185a098d6acfa85475ba4cf241879cd3`), включая heading create и три ожидаемые ошибки. observer не модифицирует код/регистры/память после стартового ABI; reference не подаётся гостю. Нет завершения гостя, полной совместимости теста или запуска игры. ПК пользователя не использовался.
