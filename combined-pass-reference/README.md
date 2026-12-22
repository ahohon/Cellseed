# Один render pass: два текстурированных треугольника, scissor и depth

Сцене хватает **одного гостевого FIFO**: текстура unit 0 в начале, затем два
законченных BEGIN/END. Между ними можно сменить положение/UV (через привязки
массивов), scissor, функцию сравнения глубины и её маску записи. Стенд не
вводит дополнительных команд RSX. Декодер работает с независимыми снимками
FIFO, вершин и texels, взятыми из выхода авторского гостевого цикла PPU.
Это снимки памяти, а не аппаратная подача через DMA.

* `decode(fifo, vertices, texture_memory, fixture_z)` возвращает сцепленные
  геометрию, UV, scissor, depth state и эталон. Поддержано ровно **два**
  неиндексированных draw по одному треугольнику, одна неизменяемая линейная
  2D-текстура nearest/clamp и одна исходная depth-only очистка. Неверное
  состояние внутри BEGIN, повторная очистка после начала геометрии, замена
  текстуры или отброшенный хвост — ошибка, не частичное изображение.
  Необновлённое состояние действует во второй области.
* Float2 в атрибуте 1 получен из гостевых байтов; роль UV задаёт **наш** shader.
  Два постоянных Z заданы тестом как аргументы, не извлечены из гостевого
  vertex shader. Software depth reference отдельно определяет, какой draw
  выиграл каждый sample, и подставляет именно его текстурированный цвет.
  Прозрачный чёрный texel не равнозначен «ничего не нарисовано».
* Vulkan использует одно цветное вложение и одно D32_SFLOAT, общие для обеих
  команд. Текстура загружается один раз, render pass открывается и очищается
  один раз, команды draw идут подряд, затем читается только цветное
  вложение. При смене depth-состояния используется другой совместимый
  graphics pipeline внутри этого же прохода. Перед каждым треугольником
  обновляются собственные UV, прямоугольник scissor и viewport; равные
  minDepth/maxDepth задают постоянный fixture Z без изменения старых SPIR-V.
  Это разрешено [Vulkan VkViewport](https://docs.vulkan.org/refpages/latest/refpages/source/VkViewport.html).
* Восемь полных эталонов 4×4: ближний/дальний в обеих очередностях;
  равные глубины при LESS и при смене на LEQUAL; запрет записи Z у первого
  draw; отключение теста у второго; отдельный scissor у ближнего;
  прозрачные texels ближнего, закрывающие более позднюю дальнюю геометрию
  при отключённом blending. Software сверяет весь RGBA **и** depth.
  Для Vulkan сверяется весь RGBA с явными масками/texels и software. Байты
  аппаратного depth image не выгружаются. Это не реализация PS3 Z-layout,
  shader translation, игрового flip или FPS.

Из дерева после `Cellseed-0.10-after-texture-guest-textured-triangle.patch`:
```sh
make -C combined-pass-reference test
make -C combined-pass-reference test-vulkan DEVICE_ARG=--require-cpu
```
Для второго нужен Vulkan с поддержкой D32_SFLOAT, glslangValidator и spirv-val;
переменные сборки описаны в `vulkan-seed/README.md`. Предшествующие источники
полей приведены в `rsx-draw-seed/README.md`, `depth-reference/README.md` и
`texture-reference/README.md`: [PSL1GHT depth](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h#L250-L276),
[vertex binding](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h#L1071-L1079)
и [texture](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h#L916-L942).
Никакие коммерческие ресурсы не используются; результаты относятся к fixture.
