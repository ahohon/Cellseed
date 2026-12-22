# Удаление свободного гостевого lwmutex

В библиотеке `sysPrxForUser` NID `0xc3476d0c` — `s32 sysLwMutexDestroy(sys_lwmutex_t *mutex)`. В поддерживаемом однопоточном профиле r3 содержит указатель на полностью доступную, выровненную на 8, 24-байтовую управляющую структуру. Неизвестный модуль с тем же NID не привязывается.

- Свободная созданная очередь без waiters: освобождается только совпадающая запись; только BE-u32 owner становится `0xfffffffe`. Число ожидающих, атрибуты, глубина рекурсии, номер очереди в гостевой памяти и padding остаются прежними. r3=0.
- Занята главным потоком, включая непустую рекурсию: `CELL_EBUSY` (0x8001000a, знаковый s32) без изменений. После удаления повторный destroy или lock на dead-маркере даёт `CELL_EINVAL`, unlock — `CELL_EPERM`. Сам маркер может сообщить ошибку, но никогда не даёт прав на освобождение.
- Одновременно возможны 64 очереди. Повторный create по прежнему адресу получает новый непрозрачный гостевой номер; таблица переиспользуется, номера не переиспользуются. После 0xffffff созданий процесс достигает явного модельного лимита, а не переполнения. Единственный источник идентичности — запись процесса плюс валидация адреса и ожидаемых гостевых полей, а не присланный гостем номер.
- Некорректный диапазон, невыровненный адрес, RX/BSS без права записи или недоступная страница: `memory-fault`, без частичной записи. Неизвестный живой объект, подмена очереди, чужой CPU, иностранный владелец, waiters или неконсистентная глубина: `model-limit`, без незаявленного планировщика и без освобождения. Удаление не освобождает память гостя и не трогает хостовые mutex.

Первичные источники: [PSL1GHT: экспорт и NID](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/sprx/liblv2/exports.h), [ABI и размещение](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/lv2/mutex.h), [RPCS3: независимое подтверждение последовательности destroy/trylock/owner и ошибок](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_lwmutex_.cpp), [значения owner](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_lwmutex.h), [значения ошибок](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/ErrorCodes.h). Код нового обработчика написан отдельно.

## Проверка

~~~sh
make -j4 test-prx-destroy
python3 tools/make_destroy_fixture.py build/destroy.elf
./build/cellseed --lv2-imports build/destroy.elf
~~~

Собственный FStub-гость наблюдает сохранённые байты, fresh ID, повторное удаление и EBUSY при рекурсии. Семь вызовов, 205 инструкций, `exit=0`. Негативные CLI-прогоны: испорченная идентичность, неполный объект, одноимённый NID в другом модуле. Отдельные C++-тесты заполняют 64 слота, удаляют из середины, пересоздают 200 раз, проверяют недоступные адреса, canaries, устаревшие токены, другой контекст и состояние остальных очередей.

## Что происходит в исходном Hello World

[Оригинальный публичный basic.ppu.elf](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/basic), SHA-256 `0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d`. В интеграционном профиле исторического ELF с TLS стало **9 из 12** кандидатов: create/lock/unlock/destroy lwmutex, getTime, TLS, getThreadId и две регистрации exitspawn. Ещё три не реализованы: 0x42b23552 (sysPrxRegisterLibrary), 0xa2c7ba64 (sysPrxExitSpawnWithLevel), 0xe6f2c1e7 (sysProcessExit).

*Естественное исполнение:* отдельная сборка с NEG остановилась на 3033-й инструкции, PC 0x14e6c, mtocrf. С дополнительным MTOCRF остановка сместилась к 3101-й, PC 0x180c0 (dcbt в .strrchr). 19 импортов, TLS есть, TTY пуст. Реального завершения или вывода этими изменениями не доказано.

*Изолированный деструктор:* `tests/optional/basic_destroy.cpp` предназначен для интегрированного профиля CELL_LV2 v4/TLS/args. Он исполняет ровно 2653 инструкции от настоящего входа до .main, затем **явно меняет только PC и LR** для независимой проверки оригинального ._Once_dtor (0x128b4); это не продолжение естественного потока. Оригинальный bl из 0x128c4 в FStub 0x18868 и возврат занимают 20 гостевых инструкций. Гостевой объект 0x21208: 0x95000002 удалён, owner стал 0xfffffffe, живых очередей 10→9, остальные не изменились; стек и TOC сохранены.

*Почему нет автоматического callback на обычном exit:* по дизассемблированию исходного ELF ._initialize (0x104dc) уже вызывает собственный .exit после .main. Этот .exit сам вызывает syscall 988, .__exit_user_prx_modules (который передаёт 0 в sys_prx_exitspawn_with_level), .__call_functions_registered_with_atexit, .__fini и ._Exit. ._Exit ведёт через ещё один 988 к ._exit, который сам вызывает .__finalize_libc и лишь затем sys_process_exit (0x10334). Одна из ранее зарегистрированных callback-функций уже включает вызов второй: автоматический вызов обеих на обычном exit рискует повторно вызвать деструкторы. [PSL1GHT](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/lv2/process.h) описывает noreturn sysProcessExit и отдельно exit-and-spawn, но не гарантирует порядок этих двух регистраторов. [RPCS3](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sysPrxForUser.cpp) явно отмечает необработанную часть process atexit; его [таблица syscall](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp) не определяет полноценной семантики 988. Это не основание молча возвращать успех. Гостевой spawn/автовызов по этим регистрациям и неописанный syscall остаются неподдержанными; raw syscall 3 не переопределён.
