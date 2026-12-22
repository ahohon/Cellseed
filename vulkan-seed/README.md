# VulkanSeed — offscreen-треугольник и побайтовое чтение

Один контролируемый тест Vulkan 1.0: отрисовать треугольник в `VK_FORMAT_R8G8B8A8_UNORM` 4×4 без окна и прочитать его в память CPU. **Не реализация RSX-шейдеров, не GPU-бенчмарк и не запуск God of War III.** Отдельный модуль; не меняет RasterSeed, RSXDrawSeed или архивы 0.4.

## Как проверяется

1. Стенд передаёт одинаковые нормализованные вершины `(-1,+1), (+1,+1), (-1,-1)` и одинаковый RGBA8 цвет собственным GLSL-шейдерам и RasterSeed. В положительном по высоте Vulkan viewport вершины получают инверсию y, чтобы совпало соглашение программного эталона.
2. Создаёт color attachment без swapchain, выполняет `vkCmdDraw(3,1,0,0)` и копирует изображение через `vkCmdCopyImageToBuffer`. Зависимость render pass обеспечивает видимость цвета для transfer, а барьер transfer → host и ожидание fence — чтение на CPU. Для некогерентного типа памяти предусмотрена инвалидация; в проверенном запуске память была когерентной.
3. Сравнивает все RGBA-байты с программным эталоном. Двенадцать центров строго внутри или вне треугольника обязаны совпасть; четыре центра точно на диагональном ребре учитываются отдельно. На ребре разрешено только значение заливки или фона, не произвольный цвет. Эталон RasterSeed независимо проверяется против точного рисунка из шести пикселей.

Проверено одной реальной отправкой команд через Mesa **Lavapipe / llvmpipe**, драйвер Mesa 25.0.7, LLVM 19.1.7, `PHYSICAL_DEVICE_TYPE_CPU`, Vulkan API устройства 1.4.305. Прочитанный результат:

```text
###.
##..
#...
....
stable_exact=12/12 full_exact=16/16 edge_disagreements=0
```

Два модуля SPIR-V проверены официальным `spirv-val`. Vulkan validation layer использовался при проверке, включая проверку синхронизации. **Физической видеокарты в этом запуске не было; производительность не измерялась.** Нет шейдеров или трасс из игр, surface/present, трансляции GCM/RSX, теста Windows или заявлений об аппаратной эквивалентности.

## Запуск

Нужны C++20, GNU Make, заголовки и loader Vulkan, ICD с graphics queue, glslang (`glslangValidator`) и опционально SPIRV-Tools (`spirv-val`). Расположите `raster-seed/` рядом или задайте `RASTERSEED=/путь/к/raster-seed`:

```sh
make -C vulkan-seed test validate-shaders
```

Никакой сети сборка не требует. Для проверки именно на CPU используйте существующий Lavapipe ICD. Путь manifest зависит от дистрибутива:

```sh
VK_DRIVER_FILES=/полный/путь/lvp_icd.json make -C vulkan-seed test DEVICE_ARG=--require-cpu
```

При наличии слоя Khronos добавьте `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`. В этом облачном прогоне утилиты, заголовки, слой и Lavapipe были распакованы из официальных Debian trixie пакетов в отдельную временную папку, без установки на хост. Подпись Release, хэш индекса и SHA-256 пакетов проверены. Для уже распакованного официального префикса Debian amd64:

```sh
prefix=/путь/к/распакованному/префиксу
export LD_LIBRARY_PATH="$prefix/usr/lib/x86_64-linux-gnu"
export VK_DRIVER_FILES="$prefix/usr/share/vulkan/icd.d/lvp_icd.json"
export MESA_SHADER_CACHE_DISABLE=true
make -C vulkan-seed test validate-shaders DEVICE_ARG=--require-cpu \
  CPPFLAGS="-I$prefix/usr/include" VULKAN_LIBS=-l:libvulkan.so.1 \
  GLSLANG="$prefix/usr/bin/glslangValidator" SPIRV_VAL="$prefix/usr/bin/spirv-val"
```

Системный loader должен быть установлен. Без ICD тест возвращает ошибку, а не заменяет Vulkan рендером RasterSeed или фиктивным сравнением. Для Linux речь о [Debian Mesa ICD](https://packages.debian.org/trixie/mesa-vulkan-drivers), [заголовках](https://packages.debian.org/trixie/libvulkan-dev), [glslang](https://packages.debian.org/trixie/glslang-tools) и [SPIRV-Tools](https://packages.debian.org/trixie/spirv-tools). Первичные ссылки Khronos: [Vulkan rasterization](https://docs.vulkan.org/spec/latest/chapters/primsrast.html), [render passes](https://docs.vulkan.org/spec/latest/chapters/renderpass.html), [image-to-buffer copy](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyImageToBuffer.html), [synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html) и [выбор ICD в loader](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/docs/LoaderDriverInterface.md).

## Гостевой PPU → команды RSX → Vulkan

~~~sh
make -C vulkan-seed test-guest-vulkan validate-shaders
~~~

Используются те же дополнительные зависимости и переменные Make, что для теста выше.
`DEVICE_ARG=--require-cpu` требует CPU-драйвер и не допускает подмены на физическую видеокарту.

Одна и та же исходная гостевая программа из теста RSXDrawSeed выполняется дважды. Каждый раз 71 гостевая инструкция копирует 56 байт FIFO и 48 байт позиций в заранее заполненные окна гостевой памяти. Стенд забирает из этих окон только записанные данные и проверяет защитные байты. RSXDrawSeed валидирует пакеты, порядок вершин и узкий формат F32 с точно представимыми Q8 позициями. Только после успешной обработки он возвращает упорядоченные вершины. **В тестовый Vulkan pipeline попадают эти три вершины, а не константы из независимого примера.** Второй запуск изменяет рёбра треугольника через входную геометрию. Неподдержанная команда проверяется отдельно: результат не содержит ни пикселей, ни вершин и не отправляется Vulkan.

После реального `vkCmdDraw` и `vkCmdCopyImageToBuffer` сравниваются все байты RGBA8 с программным результатом и двумя явными ожидаемыми рисунками 4×4. На Mesa Lavapipe (CPU, llvmpipe/LLVM 19.1.7), с включённым слоем Khronos validation, получено 16/16 для исходного треугольника и 16/16 для смещённого. Строгий результат относится к этому стенду и проверенному драйверу; это не подтверждает точность PS3. Шейдеры написаны для стенда, копирование окна буфера инициирует хост; нет MMIO, исполняемых гостевых шейдеров, настоящего flip, swapchain, игрового FPS или проверки на Windows.

### Передача scissor из гостевого FIFO в Vulkan

RSXDrawSeed публикует вершины **и** состояние каждой завершённой области
BEGIN/END, только если декодирование и программная отрисовка всей записи
успешны. В очередном треугольнике используются вершины и прямоугольник
соответствующей области. Прямоугольник не восстанавливается из эталонной
картинки. Vulkan 1.0 pipeline объявляет `VK_DYNAMIC_STATE_SCISSOR` и записывает
[`vkCmdSetScissor`](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdSetScissor.html)
перед каждым `vkCmdDraw`. Эталон читается лишь после независимого readback.
Старый однотреугольный пример по умолчанию использует всё поле 4×4.

`test-guest-vulkan` проверяет пять изображений без окна и swapchain:

| Вариант | Покрытие 4×4 |
| --- | --- |
| original, shifted | По шесть пикселей исходного и смещённого треугольников; прежние эталоны не изменились. |
| clipped | Гость записывает через три stw параметры scissor (1,0) размером 2×2. Остаются (1,0), (2,0), (1,1). |
| two-scissors | Две последовательные гостевые области в одном проходе с разными прямоугольниками. К предыдущим трём пикселям добавлен (0,0). |
| empty-scissor | Допустимая нулевая ширина. Весь результат остаётся прозрачным. |

Все 16 пикселей каждого варианта должны одновременно совпасть с маской и
программным результатом; ошибка возвращает ненулевой код. Тест отдельно
отклоняет отсутствующее состояние после испорченной команды и явно
некорректный прямоугольник. Вариант с двумя областями соединяет ограниченные
прямолинейные гостевые снимки на хосте. Это не реализация живой MMIO-очереди,
игровых шейдеров или screen flip. Локально проверено через Mesa Lavapipe,
не на физическом GPU. Метрик FPS здесь нет.
