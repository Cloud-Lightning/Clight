# 06 · 一套框架 / N 块板 —— 契约与冲突点

Clight 只有一份，被 N 个工程共享（已验证 `esp32_c3`、无线串口、`STM32G474` 三处的
`Clight` 都是指向主仓的**目录联接 / Junction**）。

于是得到一条判据：

> **凡是"框架里只有一份、但每个工程需要不同内容"的东西，都是冲突点。**
> 也就是所谓"一对多"。

实测下来这类冲突只有 **三种**，即下面的 A / B / C。除此之外的框架改动都属于
"底层更新"，是正常演进，不是冲突。

---

## A. 生成物 —— 必须每工程一份（已修）

### 症状
所有工程把生成的 C++ API 头写到同一个主仓目录 `bsp/api/`，互相覆盖。

### 根因
`tools/clight_codegen/generate_cpp_api.py` 会**主动 `unlink()` 不属于本板卡的旧头文件**
（见该脚本 1867–1870 行附近）。多工程共用一个 `--out-root` 时，后配置的工程就会
把先配置工程的头删掉。表现是"单独编能过、一起编就莫名少头文件"。

### 修法
引入"输出根"变量，默认落在**各自工程的 build tree**：

| 平台 | 调用点 | 变量 |
|---|---|---|
| STM32 | `cmake/clight_stm32.cmake`（`clight_add_stm32_library`） | `CL_API_OUT_ROOT` |
| ESP32 | 框架根 `CMakeLists.txt` | `CL_API_OUT_ROOT` |
| HPM   | `templates/app/hpm/app/cmake/hpm_app.cmake`（+ 工程自己的那份） | `CLIGHT_API_OUT_ROOT` |

默认值一律 `${CMAKE_BINARY_DIR}/clight_api`：

```
<build>/clight_api/bsp/api/*.hpp
<build>/clight_api/manifest/<board>.json
```

### include 拼写要覆盖两种
工程代码里两种写法都在用，所以 include 路径必须同时暴露**两级**：

| 写法 | 需要暴露的根 |
|---|---|
| `#include "bsp/api/Gpio.hpp"` | `${CL_API_OUT_ROOT}` |
| `#include "Gpio.hpp"`         | `${CL_API_OUT_ROOT}/bsp/api` |

三个平台都已按此补齐（`clight_stm32.cmake`、框架根 `CMakeLists.txt`、
`hpm_app.cmake`）。

### 附带收益
不再共用目录之后，**多个工程可以并行编译**（此前必须串行，否则互相删头）。

### 注意
不要在主仓 `bsp/api/` 放 `.hpp`。工程 `CMakeLists.txt` 自己的 include 目录
**排在**被链接库的 INTERFACE 目录之前，残留的旧头会**静默遮蔽**新生成的。

---

## B. 编译期绑定 —— 必须由板卡决定，不能由芯片决定（已修）

### 症状
同一个框架，G431 过、G474 挂：

```
bsp_tim_stm32.cpp:47: error: 'MX_TIM3_Init' was not declared in this scope
bsp_tim_stm32.cpp:89: error: 'htim3' was not declared in this scope
bsp_pwm_stm32.cpp:68/69: 'htim3' / 'MX_TIM3_Init' 未声明
bsp_spi_stm32.cpp:35: error: 'MX_SPI3_Init' was not declared
bsp_spi_stm32.cpp:228: error: 'hspi3' was not declared
```

### 根因
`#if defined(TIM3)` 里的 `TIM3` 是 **CMSIS 的芯片级宏**——只要这颗 MCU 硅片上有 TIM3，
它就一定被定义。而 `htim3` / `MX_TIM3_Init` 是 **CubeMX 工程级**的产物，只有该工程
在 CubeMX 里勾了 TIM3 才会生成。

- G431 勾了 TIM3 / SPI3 → 裸守卫"碰巧"正确 → 编过。
- G474 没勾 → 守卫仍然为真 → 引用不存在的符号 → 编译失败。

这就是"底层不适配一对多"最典型的样子：**守卫的粒度错了，用了芯片的粒度去判断工程的事实。**

### 修法
沿用框架**本来就有的**约定 `BSP_STM32_ENABLE_<PERIPH>_BINDING`（原先只用在
`USART1` / `SPI2` / `SPI6` / `TIM12` 上），补齐到 `TIM1/TIM2/TIM3/SPI1/SPI3`：

```cpp
#if defined(TIM3) && defined(BSP_STM32_ENABLE_TIM3_BINDING)
static void tim_init_fn_tim3() { MX_TIM3_Init(); }
#endif
```

```c
/* board_config.h */
#define BSP_STM32_ENABLE_TIM1_BINDING 1
#define BSP_STM32_ENABLE_TIM2_BINDING 1
#define BSP_STM32_ENABLE_SPI1_BINDING 1
```

### 新增板卡必须遵守的配平规则
> **`BSP_*_LIST` 里出现的外设，必须在 `board_config.h` 里同时定义对应的
> `BSP_STM32_ENABLE_<PERIPH>_BINDING`。**

现有两块板：

| 板卡 | 拥有的句柄 | 定义的开关 |
|---|---|---|
| `g474_foc` | TIM1, TIM2, SPI1 | `TIM1` `TIM2` `SPI1` |
| `g431_foc` | TIM1, TIM2, TIM3, SPI1, SPI3 | `TIM1` `TIM2` `TIM3` `SPI1` `SPI3` |

### 取舍（必须知道）
加了开关之后，**忘写开关不再是编译错误**，而是运行时
`attach_*_bindings()` 找不到 handle → 返回 `BSP_ERROR_PARAM`（静默半失败）。
换来的是"没有该外设的板卡不再被另一个板卡的代码拖挂"，这个交换是值的。
若要同时拿回编译期保护，可按需加一条静态断言（思路：用 X-macro 把 `BSP_*_LIST`
展开成"每项一个标志"的 `static_assert`）。

---

## C. 可选件 —— 必须允许"不存在"（已修 + 一个待办）

### C1. 接口头的兜底清单引用了不存在的符号
84 个 `bsp/interface/bsp_*.h` 中，**约 60 个**的兜底默认值形如：

```c
#ifndef BSP_EWDG_LIST
#define BSP_EWDG_LIST(X) \
    X(BSP_EWDG_MAIN, BSP_EWDG_MAIN_BASE, BSP_EWDG_MAIN_CLK_NAME, ...)
#endif
```

而 `BSP_EWDG_MAIN_BASE` **没有任何板卡定义过**。后果：凡是"没有这个外设"的板卡
必然编译失败——G474 没有独立看门狗，就撞上了：

```
bsp_ewdg.h:23: error: 'BSP_EWDG_MAIN_BASE' was not declared in this scope
```

**唯一写对的是 `bsp_trgm.h`**：未定义时给**空列表**。这就是该推广的样板。
已按此修 `bsp_ewdg.h`：

```c
#ifndef BSP_EWDG_LIST
#if defined(BSP_EWDG_MAIN_BASE)
#define BSP_EWDG_LIST(X) X(BSP_EWDG_MAIN, BSP_EWDG_MAIN_BASE, ...)
#else
#define BSP_EWDG_LIST(X)          /* 本板没有看门狗 → 空列表 */
#endif
#endif
```

配套：列表为空时 `BSP_EWDG_MAX == 0`，`bsp_ewdg_stm32.cpp` 里的
`s_ewdg_map[BSP_EWDG_MAX]` 会变成**零长数组**。因此把真实现放在
`#if BSP_EWDG_MAX > 0` 里，`#else` 提供返回 `BSP_ERROR_UNSUPPORTED` 的 stub。

> 剩下约 59 个接口头是**同一类隐患**，只是当前两块板卡恰好都显式定义了自己用到的
> 清单，所以还没触发。见"已知遗留"第 1 条。

### C2. 可选中间件不能被强制包含
`bsp_usb_cdc_stm32.cpp` 无条件：

```cpp
extern "C" { #include "usb.h"; #include "tusb.h" }
```

G474 工程没有 TinyUSB → `fatal error: usb.h: No such file or directory`。

修法：**让构建系统去探测，而不是让板卡去声明**（这样增删 USB 不会弄坏其它板）：

`cmake/clight_stm32.cmake`：

```cmake
if(EXISTS "${CMAKE_SOURCE_DIR}/Core/Inc/usb.h"
   AND EXISTS "${CMAKE_SOURCE_DIR}/Middlewares/Third_Party/tinyusb/src")
    target_compile_definitions(${target} PUBLIC BSP_USB_CDC_ENABLED=1)
endif()
```

`bsp_usb_cdc_stm32.cpp`：用 `#if defined(BSP_USB_CDC_ENABLED)` 包住真实现，
`#else` 提供 stub（`init`/`write` 返回 `BSP_ERROR_UNSUPPORTED`，`read`/`available` 返回 0）。

实测：G431 打出 `Clight: TinyUSB detected -> USB CDC port enabled`，
G474 打出 `Clight: no TinyUSB in this project -> USB CDC compiled as stubs`。

---

## D. 板级清单 —— API 清单必须与板卡成对（本次新增机制）

### 症状
`esp32_c3` 工程换成指向主仓的框架之后：

```
clight_api/bsp/api/Gpio.hpp:28:20: error: 'BSP_GPIO_LED1' was not declared
                                   in this scope; did you mean 'BSP_GPIO_LED'?
clight_api/bsp/api/Gpio.hpp:30:20: error: 'BSP_GPIO_KEY1' was not declared
...（LCD_CS / LCD_DC / LCD_RESET / LCD_BACKLIGHT 同样）
```

### 根因
**生成的头文件来自哪份清单，和板卡实际有什么引脚，是两处手写、互不校验的东西。**

- `config/clight/esp32.yaml` 的 `board` 是 `esp32s3_devkitc`：列了 `Led1 / Key1 / Key2 /
  LcdCs / LcdDc / LcdReset / LcdBacklight`。
- `bsp/chip/esp32/board_config.h` 在 C3 分支下只定义了一个 `BSP_GPIO_LED`。

于是 `Gpio.hpp` 里 `static constexpr ... = BSP_GPIO_LED1;` 必然找不到符号。

关键推论（比症状本身重要）：

> **API 清单是板级的，不是芯片族的。** C3 / C5 / S3 在一块 ESP32 家族里
> 能提供的外设集合根本不同，所以"框里只有一份 `esp32.yaml`"本身就是 A/B 类冲突。

而且还有第二层：清单一旦变小，**那些 `#include "Gpio.hpp"` 的模块就找不到头文件了**
（`Ec11 / St7789 / Bmi088 / Ssd1306`）。所以

> **源文件列表也必须跟着板卡走**，不能是框架里一份写死的全量清单。

### 修法
新增一个概念，与已有的 `<board>.yaml` **同名对称**：

```
config/clight/boards/<board>.yaml     -> 生成哪些 C++ API 头
config/clight/boards/<board>.cmake    -> 编译哪些源（本文件）
```

`<board>.cmake` 可设三个可选的列表：

```cmake
set(CL_BOARD_PORTS    gpio spi uart rmt wifi)
set(CL_BOARD_SERVICES NvsService WifiService HttpServerService BleService)
set(CL_BOARD_MODULES  Ws2812 UdpSocket)
```

- **不写 = 全部**。没写 profile 的板卡（如无线串口 C5）行为与以前完全一致。
- 工程只要在自己的顶层 `CMakeLists.txt` 里声明一次：

```cmake
set(CL_BOARD "esp32c3_clight_gateway" CACHE STRING "Clight board profile")
set(IDF_TARGET "esp32c3" CACHE STRING "ESP-IDF target")
```

框架根 `CMakeLists.txt` 就据此**自动**推导出三样东西，全部带回退：

| 推导 | 首选 | 回退 |
|---|---|---|
| API 清单 `CL_API_CONFIG` | `config/clight/boards/<board>.yaml` | `config/clight/esp32.yaml` |
| 引脚表 `CL_ESP32_CHIP_CONFIG_DIR` | `bsp/chip/esp32/boards/<board>/` | `bsp/chip/esp32/` |
| 源列表 | `<board>.cmake` 里的三个列表 | 全部 |

### 一块板 = 三个文件，必须互相一致

| 文件 | 回答的问题 |
|---|---|
| `config/clight/boards/<board>.yaml` | 这块板要暴露哪些 **C++ API** |
| `config/clight/boards/<board>.cmake` | 这块板要编译哪些 **源文件** |
| `bsp/chip/esp32/boards/<board>/board_config.h` 或 `bsp/chip/esp32/board_config.h` | 这块板有哪些 **引脚/实例** |

配平规则（ESP32 侧版）：

> **`.yaml` 里出现的每个 instance，必须在 `board_config.h` 的对应 `BSP_*_LIST` 里存在；
> 每个模块依赖的 API，必须在 `.yaml` 里存在，否则就把它从 `CL_BOARD_MODULES` 里拿掉。**

### ESP32 引脚表的粒度（已知取舍）
`bsp/chip/esp32/board_config.h` 是**芯片级**文件，目前用
`#if defined(CONFIG_IDF_TARGET_ESP32C3) / ESP32C5 / else` 三段处理 C3 / C5 / S3。

这**正确**地解决了"同芯片族、不同芯片"，但**不能**解决"同芯片、不同板"
（两块都是 C3、引脚不同）。真有这种需求时，把那份 `board_config.h` 放进
`bsp/chip/esp32/boards/<board>/`，CMake 侧**无需改动**——`CL_ESP32_CHIP_CONFIG_DIR`
会自动认这个目录。

---

## E. 框架自身有多份副本 —— 从"一对多"变成"N 对 N"

### 症状
把 `esp32_c3` 的 `Clight` 换成指向主仓的联结之后，**工程反而编不过了**：
app 里 10 个函数找不到定义（`UdpSocket::readFrom/writeTo/bind`、
`BleService::notify/onReceive`、`HttpServerService::registerPost`、`bsp_rmt_wait_done`、
`BSP_WS2812_PIXEL_COUNT`）。

### 根因
桌面上**存在三棵各自漂移的框架树**：

| 树 | 状态 |
|---|---|
| `C:\Users\12715\Desktop\Clight`（主仓） | STM32 侧 / 工具链 / 文档更新 |
| `_待清理_20261001\Clight副本_esp32_c3` | **ESP32 侧一组能力更新**，主仓根本没有 |
| `_待清理_20261001\Clight副本_无线串口_ESP32C5` | 更旧 |

而且后者不是"新版的通用框架"，而是 **C3 工程自己魔改的瘦身分板版**：
`set(CL_API_OUT_ROOT ${CL_ROOT})`（A 类写法）、`CL_ESP32_GATEWAY_MINIMAL` 开关、
砍掉大部分 SRCS/REQUIRES/module、`esp32.yaml` 换成只含 4 个模块的板级清单。

**所以"把工程都指向主仓"这一步，只有在主仓真的包含所有副本的最新内容之后才是对的。**

### 修法（本次执行）
以主仓为**唯一真源**，把副本中严格超集的内容并入：

| 并入的文件 | 内容 |
|---|---|
| `bsp/interface/bsp_rmt.h` | `+bsp_rmt_ws2812_write` `+bsp_rmt_wait_done` |
| `bsp/port/esp32/bsp_rmt_esp32.cpp` | 完整的 WS2812 RMT 编码器实现（原先只有 stub） |
| `bsp/chip/esp32/board_config.h` | **C3 分支**（GPIO/SPI/UART/WS2812 引脚） |
| `modules/Ws2812/{hpp,cpp}` | `Ws2812(bsp_rmt_instance_t, ...)` 构造 |
| `modules/UdpSocket/{hpp,cpp}` | `bind` / `writeTo`×2 / `readFrom`，并把 `bind(` 修成 `::bind(` |
| `services/esp32/BleService.{hpp,cpp}` | NimBLE 真实现 + `notify` / `onReceive` |
| `services/esp32/HttpServerService.{hpp,cpp}` | `start(port, registerDefaultRoutes)` + 带 `userCtx` 的重载 |

验证方式：**逐文件 diff，确认每个文件都是"纯增加"**（`+N/0`）或是把 stub 换成真实现，
再动。这一组全部满足"副本 = 主仓的超集"，所以合并没有破坏性。

副本里那份瘦身 `CMakeLists.txt` / `esp32.yaml` **不合并**——它要做的事，
现在由 D 节的 `CL_BOARD_*` profile 用**框架内**的方式表达，
增益相同，但不再需要每个工程 fork 一份框架。

### 踩坑记录（下一次合并必看）
**PowerShell 的 `Copy-Item` 会保留源文件的 `LastWriteTime`。**

于是合并进来的文件 mtime 是副本的旧时间（6 月），而 build tree 里的 `.obj` 是刚生成的，
**ninja 判定"无需重编"，直接沿用旧目标文件**。表现极具迷惑性：
头文件是新的（编译期通过），目标文件是旧的（链接期炸）：

```
undefined reference to `UdpSocket::readFrom(...)`
undefined reference to `BleService::notify(...)`
```

合并完必须把文件时间戳刷成当前，再编译：

```powershell
(Get-Item $path).LastWriteTime = Get-Date
```

---

## 以后什么情况才需要"大改"

只有两条：

### 1. 底层更新
换芯片 / HAL 升级 / SDK 升级。改 `bsp/port/<platform>`，接口头不动，
`board_config.h` 按需补。**这是正常演进。**

实例（本次就发生了）：ESP-IDF 6.x 给 `ledc_channel_config_t` 加了一个 `deconfigure`
字段，而 `bsp_pwm_esp32.cpp` / `bsp_pwmv2_esp32.cpp` 用的是指定初始化器
（designated initializer）。ESP-IDF 全局开 `-Werror=missing-field-initializers`，
于是：

```
bsp_pwm_esp32.cpp:88:5: error: missing initializer for member
'ledc_channel_config_t::deconfigure' [-Werror=missing-field-initializers]
```

修法就是补一行 `.deconfigure = false,`（位置必须在 `.flags` **之后**——C++ 的指定
初始化器要求按声明顺序）。这类修改只动 port 文件，不碰接口契约。

### 2. 底层不适配"一对多"
这是唯一需要动框架结构的。判据（命中任一条就是缺口）：

| 判据 | 这属于 |
|---|---|
| a) 框架里出现"每工程必须不同的可写文件"（生成物/缓存/日志） | A 类 |
| b) 框架里出现只可能来自某个工程的符号（`htimN`、`MX_*_Init`、工程头文件） | B 类 |
| c) 框架里出现"在没有该外设的板卡上必然失败"的默认值或强制 include | C 类 |
| d) 框架把某个板卡/工程的名字写死（`#if defined(BOARD_X)`）而不是由清单驱动 | B 类变体 |
| e) 框架里有一份"板级可变量 + 板级不可变量"混在同一文件（API 清单 vs 引脚表） | D 类 |
| f) 框架本身存在**第二份可写的副本** | E 类 |

前六条都满足，就可以说框架对"再加一块板"是**不会再疼**的。

> 其中 f) 是元问题：它会让 a–e 全部复活。**只要框架有多份可写副本，
> 迟早会各自漂移，"一对多"就退化成"N 对 N"。** 因此"唯一真源 + 联结"
> 是其它一切修法的前提。

---

## 新增板卡 checklist（增量）

### STM32 侧

1. 生成 vendor 包，写 `bsp/chip/stm32/boards/<board>/board_config.h`：
   声明 `BSP_*_LIST`，**只列本板真的有的外设**。
2. **对每个列出的外设补 `BSP_STM32_ENABLE_<PERIPH>_BINDING`**（见 B 的配平规则）。
3. 写 `config/clight/boards/<board>.yaml`，描述要生成的 C++ API 清单。
4. 工程 `CMakeLists.txt`：设 `CL_STM32_CHIP_CONFIG_DIR` 指向第 1 步的目录，
   然后 `include("${CL_ROOT}/cmake/clight_stm32.cmake")` + `clight_add_stm32_library(clight_stm32)`。
5. **不要**在自己的 include 路径里写 `${CL_ROOT}/bsp/api`——框架已经暴露了 out-root，
   自己再写一份会因为 include 顺序遮蔽新生成的头。
6. 干净 configure 一次，确认头落到了 `<build>/clight_api/bsp/api`。

### ESP32 侧

1. 在**工程自己的顶层 `CMakeLists.txt`** 里声明板卡名，这是唯一的入口：

   ```cmake
   set(CL_BOARD  "<board>"  CACHE STRING "Clight board profile")
   set(IDF_TARGET "<chip>"  CACHE STRING "ESP-IDF target")
   ```

2. 写 `config/clight/boards/<board>.yaml`（C++ API 清单）。
3. 写 `config/clight/boards/<board>.cmake`（要编哪些 ports / services / modules）。
   **不写的板卡 = 全部编译**，所以只有需要瘦身的板卡才写这个文件。
4. 引脚：默认用芯片级 `bsp/chip/esp32/board_config.h`（内部按
   `CONFIG_IDF_TARGET_*` 分支）。**同一颗芯片要出第二块板**时，才需要
   `bsp/chip/esp32/boards/<board>/board_config.h`——CMake 会自动认，不用改。
5. 三者配平：`.yaml` 里每个 instance → `board_config.h` 里必须有；
   每个 `CL_BOARD_MODULES` 里模块依赖的 API → `.yaml` 里必须有。
6. 工程路径**必须是纯 ASCII**（见"已知遗留"第 4 条）。

---

## 复现验证

```powershell
# STM32（G474 / G431）
$env:PATH = "E:\ST\STM32CubeCLT_1.18.0\GNU-tools-for-STM32\bin;E:\ST\STM32CubeCLT_1.18.0\CMake\bin;E:\ST\STM32CubeCLT_1.18.0\Ninja\bin;" + $env:PATH
cmake -S <工程目录> -B <工程目录>\build_verify -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build <工程目录>\build_verify -- -k 0     # -k 0 = 一次看全所有错误

# HPM
cmake -S <app 目录> -B <app 目录>\build_verify -G Ninja `
      -DBOARD=hpm5e31_lqfp -DHPM_BUILD_TYPE=flash_xip -DCMAKE_BUILD_TYPE=debug
cmake --build <app 目录>\build_verify -- -k 0

# ESP32：不要直接调 idf.py（绕过 export 会导致找不到工具链）。
# 用 IDF 自己的 cmake，环境由 idf_tools.py export 提供。
# 注意 idf_tools.py export 的 PATH 末尾带字面量 %PATH%，要替换掉。
```

---

## 已知遗留 / 待办

1. **约 59 个接口头的兜底清单仍引用未定义符号**（C1 同类）。批量修法是机械的
   （照 `bsp_trgm.h` 把兜底改成空列表），但"空列表"会让 `BSP_XXX_MAX == 0`，
   相应 port 文件的 `s_xxx_map[BSP_XXX_MAX]` 需要同步加 `#if BSP_XXX_MAX > 0`。
   当前两块板卡都没触发，**登记为隐患**。
2. `bsp_pwm_stm32.cpp` 末尾的 `TIM1_UP_IRQHandler` / `TIM1_CC_IRQHandler` 硬编码了
   `s_pwm_map[BSP_PWM_MAIN]`。若某板卡的 `BSP_PWM_LIST` 不用 `BSP_PWM_MAIN` 这个名字
   就会编译失败。建议改成按 `base` 查表。
3. `bsp_tim_stm32.cpp` 顶部 `#if BSP_STM32_FRAMEWORK_OWNS_TIM_IRQ_HANDLERS`（默认 0）
   的块里引用了 `BSP_TIM_ADC_TRIGGER` / `BSP_TIM_MAIN`，同样是硬编码。打开该开关的
   板卡需要自己提供这两个枚举名。
4. **ESP32 工程不要放在非 ASCII 路径下**。`04_无线串口_ESP32C5` 这类目录名会让
   ESP-IDF 的 `--specs=` 路径被破坏，报
   `cannot read spec file '.../04_\x0a_ESP32C5/.../specs/picolibc.specs': Invalid argument`。
   这是工具链/路径问题，与框架无关。
5. `esp32_c3` 工程缺 `dependencies.lock` / `managed_components`，而当前环境无外网，
   无法解析 `Clight/idf_component.yml` 里的 `lvgl/lvgl`。已从无线串口工程复制同版本
   依赖以便离线构建（`dependencies.lock` 的 `target` 已改为 `esp32c3`）。
6. **ESP-IDF 会把组件 CMakeLists 在 `cmake -P` script 模式下再解析一遍**
   （requirements 展开）。该模式没有 CMake cache，看不到工程声明的 `CL_BOARD`，
   日志里表现为先打印几次 `board='esp32_generic'`、最后才是真板卡。
   框架已用 `if(CMAKE_SCRIPT_MODE_FILE) ... else() ... endif()` 把 codegen 挡在 script
   模式之外——**别把生成物写操作放在 script 模式会执行的路径上**。
   顺带一个诊断技巧：`idf_component_register` 的 SRCS 为空时组件会退化成 INTERFACE 库，
   报错却是最后一行 `target_compile_options may only set INTERFACE properties on
   INTERFACE targets`，离病因很远。在 register 前 `message(STATUS "lib='${COMPONENT_LIB}'")`
   能立刻定位。
7. `esp32_c3` 已声明 `CL_BOARD="esp32c3_clight_gateway"`。无线串口（C5）**没有**声明，
   走通用回退（全量），行为与以前一致；它要瘦身的话照 D 节写一份
   `config/clight/boards/<board>.{yaml,cmake}` 即可。
8. **本机沙箱有"每轮删除配额"**：同一轮里反复 configure/build 会撞上
   `[safe-delete][SAFE_DELETE_BULK_CONFIRM_REQUIRED] {"count":50,"threshold":50,"scope":"turn"}`，
   而 IDF 的组件管理器每次 configure 都要删一个 `.temp`。这不是代码问题；
   单独跑一次 configure（或让该次命令不受沙箱约束）即可通过。
