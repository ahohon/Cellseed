# Texture reference: unit 0, ARGB8 / RGB565, point sampling

0.60 adds [D8R8G8B8 dummy-byte packed RGB](../docs/RSX-D8RGB888-060.md).

0.59 adds [D1R5G5B5 dummy-bit packed RGB](../docs/RSX-D1RGB555-059.md).

0.58 adds a separately bounded packed RGB565 path; see [observable reference and independent all-code GPU proof](../docs/RSX-RGB565-058.md). The text below describes the original ARGB8 profile.

Этот автономный стенд распознаёт **проверяемый поднабор команд**, а не полную
текстурную подсистему PS3. Из ограниченного big-endian FIFO он принимает
параметры фрагментного текстурного слота 0 на подканале 0:

| Регистр | Что допускает этот тест |
| --- | --- |
| 0x1a00 / 0x1a04 OFFSET/FORMAT | Смещение и одно точное SDK-слово: 2D, location 0, linear A8R8G8B8, normalized coordinates, mip count 1, no border. |
| 0x1a10 REMAP | Только тождественная перестановка каналов (0xaae4). Название регистра `SWIZZLE` у SDK здесь **не** означает tiled layout памяти. |
| 0x1a18 SIZE0 / 0x1840 SIZE1 | Ширина/высота 1–256, depth=1, pitch в байтах; ненулевой pitch кратен четырём, зарезервированные биты должны быть нулём. |
| 0x1a0c ENABLE | Текстура включена, LOD=0; без анизотропии. |
| 0x1a14 FILTER / 0x1a08 WRAP | Min/mag nearest, bias 0, SDK conversion-selector 1; clamp-to-edge для S/T/R. Convolution как режим фильтра не выполняется. |

**Проверка памяти.** Входной буфер — локальная договорённость стенда, не
утверждение о VRAM реальной PS3. Слева направо, сверху вниз, четыре байта
A,R,G,B на texel, первые данные начинаются в `offset`, шаг строк `pitch`.
В fixture четырёхбайтовые offset/alignment, но реальный RSX может предъявлять
другие требования. До чтения проверяется размер последнего texel с 64-битным
расчётом `offset + (height-1)*pitch + width*4`. Проверяются каждый регистр,
подканал, формат, буфер и отсутствие пропущенных полей. Unknown/missing,
нелинейные и mipmapped форматы, ненулевая bias и rank вне поднабора —
явный отказ. Нулевой offset отличается от неустановленного. Межстрочные
padding-байты не являются texels; trailing padding после последней строки
не требуется. Ограничения входа: 4 КиБ FIFO и 16 МиБ memory snapshot.

**Software.** Нормализованные координаты передаются как signed Q16.16; выбор
`floor(uv*extent)` обрезается до диапазона допустимых texels. Это правило
эталонного sampler, не измерение точности реального RSX. Тест использует
PPU lwz/stw для переноса FIFO в охраняемое гостевое окно и подаёт именно его
на декодер. Четыре многоканальных образца 2×2 имеют разную прозрачность,
ненулевой offset, padding с заметным шаблоном, известные RGBA8.

**Vulkan.** Отдельный compute shader использует реальный `sampler2D` /
`textureLod(...,0)` и `VkSampler` с NEAREST/CLAMP_TO_EDGE; исходные 4 RGBA texels
загружаются через staging в отдельный 2×2 sampled image. Результат возвращается
из storage buffer. Software-картинка не загружается как результат и не служит
единственным oracle: все 48 RGBA8 сравниваются и с явным эталоном. Проверяются
внутренние координаты, выход за края и поворот системы координат. Это fixture
на Vulkan, а не перевод гостевого PS3 fragment program, не интеграция в игру,
не проверка swizzled layout или скорость в FPS. При отсутствии ICD/совместимой
host-visible coherent памяти тест не заменяется software-ответом.

## Запуск

В дереве 0.10 с последовательно применёнными guest-scissor и depth patches:
```sh
make -C texture-reference test
make -C texture-reference test-vulkan DEVICE_ARG=--require-cpu
# Свои совместимые снимки; U и V пишутся целыми Q16 (32768 означает 0.5):
texture-reference/build/texture-probe STATE-BE.bin GUEST-TEXELS.bin 32768 0
```
Для GPU-теста нужны C++20, Vulkan loader/headers, glslangValidator и spirv-val.
Настройки отдельного префикса и Lavapipe — как в `vulkan-seed/README.md`.
Ограниченный внешний probe использует binary CLI, а `cli_test.py` содержит
короткий воспроизводимый пример обеих входных последовательностей.

**Первичные источники:** [PSL1GHT LoadTexture](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h#L916-L942),
[TextureControl/Filter/WrapMode](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h#L966-L1005),
[форматы и ремап](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/gcm_sys.h#L215-L316),
[SIZE1](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h#L4696-L4701),
[регистры адреса, формата, remap, фильтра и размера](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h#L4734-L4880),
[Khronos VkSamplerCreateInfo](https://docs.vulkan.org/refpages/latest/refpages/source/VkSamplerCreateInfo.html).
