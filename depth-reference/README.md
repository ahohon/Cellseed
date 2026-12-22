# Depth reference: overlap 4×4, не игровая производительность

Это отдельный тест: открытый командный формат RSX → строгая проверка состояния
→ программный эталон; дополнительно можно сравнить цвет с реальным offscreen
Vulkan pass. Он **не** добавляет поддержку коммерческой игры и не моделирует
расположение PS3 depth surface в памяти.

* Открытые методы PSL1GHT: DEPTH_FUNC (0x0a6c, 0x200…0x207), DEPTH_WRITE_ENABLE
  (0x0a70, 0 или 1), DEPTH_TEST_ENABLE (0x0a74, 0 или 1); CLEAR_VALUE_DEPTH
  (0x1d8c) только записывает значение, CLEAR_BUFFERS (0x1d94) с битом 0
  запрашивает очистку глубины. Принимается нулевой NOP следом за очисткой,
  как у PSL1GHT. Все параметры задаются явно; нет выдуманных начальных состояний.
* Для fixture принимается **только** depth-only clear с ранее записанным словом
  0xffffff00. Это значение встречается в публичном примере PSL1GHT. Стенд
  **сам определяет**, что такой запрос очищает все 16 своих целочисленных
  depth-ячеек до 65535, не меняя цвет. Такое ограничение не доказывает
  произвольную распаковку depth/stencil, форматы/адреса ZETA или поведение
  аппаратного clear со scissor. Иные clear-маски либо значения на момент
  clear, команды формата поверхности и неизвестные методы явно отклоняются.
* Гостевой PPU-код переписывает команды настройки/очистки в ограниченный
  выходной снимок реальными lwz/stw. Реальный декодер FIFO проверяет снимок.
  Отдельный PPU-фикстур выдаёт команды и позиции двух частично перекрывающихся
  треугольников; софт-декодер проверяет их geometry. Порядок снимков задаёт
  стенд: это не live MMIO-очередь. **Постоянные Z 16384/49152 и цвета назначает
  тест**, они не извлекаются из гостевого шейдера или layout ZETA. Software
  проверяет каждый цвет и каждое значение своего depth buffer, включая 8
  сравнений × 3 отношения, mask, выключенный тест, повторную очистку и отсутствие
  частичного результата при ошибке.
* Для Vulkan используется специально созданное вложение D32_SFLOAT, одна
  начальная очистка до 1.0, один фиксированный набор depth state на проход
  и нормализация эталонного Z на 65535. Смена state/повторный clear внутри
  одного прохода в Vulkan-тесте явно отклоняются, хотя software reference их
  выполняет. Вариант без depth не запрашивает такое вложение. Сравнивается
  **исключительно RGBA8 readback** через Vulkan (не байты GPU depth image).
  Равные/переставленные глубины и обе маски меняют ожидаемый цвет на пересечении.
  Нет сравнения с реальной PS3 или измерения игрового FPS.

## Проверка

Из корня исходного архива 0.12 (оба модуля уже включены, применять патч не нужно):
```sh
make -C depth-reference test
make -C depth-reference test-vulkan DEVICE_ARG=--require-cpu
```
Для второго запуска нужны Vulkan headers/loader, поддержка D32_SFLOAT,
glslangValidator, spirv-val и ICD; переменные, включая пути к Khronos validation
и Lavapipe, описаны в `vulkan-seed/README.md`. Нужно заново собрать вершинный
SPIR-V из этого дерева, а не подставлять старый файл: шейдер использует
предусмотренное поле push constants для fixture Z. Варианты без глубины
передают в это поле прежний ноль.

Первичные источники: [PSL1GHT: три настройки depth](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h#L250-L276);
[регистры и сравнения](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h#L4578-L4589);
[Envytools: independent register database](https://github.com/envytools/envytools/blob/master/rnndb/graph/nv30-40_3d.xml#L351-L353);
[регистр и маска очистки](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h#L4910-L4918);
[реальная последовательность ClearSurface](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h#L359-L368);
[публичный пример clear value](https://github.com/ps3dev/PSL1GHT/blob/master/samples/graphics/rsxtest/source/main.cpp#L417-L423);
[Khronos: Vulkan depth state](https://docs.vulkan.org/refpages/latest/refpages/source/VkPipelineDepthStencilStateCreateInfo.html).
