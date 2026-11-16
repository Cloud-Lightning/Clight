# Clight VSCode Helper

这是 Clight 框架的 VSCode 辅助插件。它不替代 CMake、ESP-IDF、CubeMX
或 HPM SDK，只把常用工程动作收口到 VSCode 命令和左侧 Clight 面板。

## 功能

- 选择当前平台：`STM32`、`HPM`、`ESP32`。
- 重新生成统一 C++ API。
- 打开 `board_config.h`、App 主入口、App CMake。
- 创建缺失的 App 接入层：`Clight: Ensure App Layer`。
- 配置、编译、烧录 STM32/HPM/ESP32 工程。
- 打开 ESP-IDF 终端，编译 ESP32 TinyUSB Device/Host 变体。

## App 接入层

`Clight: Ensure App Layer` 会从 `Clight/templates/app/<platform>` 复制模板到当前
工程根目录。已有文件不会被覆盖。

生成结果：

- ESP32：`CMakeLists.txt`、`main/main.cpp`、`main/CMakeLists.txt`、`app/AppMain.*`、`app/sdkconfig.defaults`。
- HPM：`app/CMakeLists.txt`、`app/cmake/hpm_app.cmake`、`app/src/main.cpp`、`app/src/AppMain.*`、`app/boards/README.md`。
- STM32：`app/AppMain.*`、`app/ClightAppEntry.h`。

业务统一入口固定为：

```cpp
void AppMain();
```

## 开发运行

```powershell
cd C:\Users\12715\Desktop\Clight\tools\vscode-clight
npm install
npm run compile
code --extensionDevelopmentPath=C:\Users\12715\Desktop\Clight\tools\vscode-clight C:\Users\12715\Desktop\Clight
```

也可以用 VSCode 打开 `tools/vscode-clight` 后按 `F5` 运行扩展宿主窗口。

## 推荐工作区配置

把下面内容放到工程 `.vscode/settings.json`，路径按实际机器调整：

```json
{
  "clight.root": "Clight",
  "clight.platform": "hpm",
  "clight.cmakePath": "cmake",
  "clight.pythonPath": "python",
  "clight.hpm.buildDir": "${workspaceFolder}/build/hpm5e31-ecat-flash-xip",
  "clight.hpm.configureArgs": [
    "-GNinja",
    "-DBOARD_TYPE=hpm5e31_lqfp",
    "-DHPM_BUILD_TYPE=flash_xip",
    "-DCMAKE_BUILD_TYPE=debug"
  ],
  "clight.esp32.buildDir": "build",
  "clight.esp32.idfPath": "E:\\esp\\v6.0.1\\esp-idf",
  "clight.esp32.pythonPath": "C:\\Espressif\\tools\\python\\v6.0.1\\venv\\Scripts\\python.exe"
}
```

## 分层边界

- `Clight/bsp/interface`：统一 C BSP 接口。
- `Clight/bsp/port/<platform>`：平台 BSP 实现。
- `Clight/bsp/chip/<platform>/board_config.h`：板级资源和能力声明。
- `Clight/bsp/api`：统一 C++ API。
- `Clight/modules`：BMI088、WS2812、TinyUSB、显示屏等模块。
- `app/`：项目业务代码，不能放回 Clight 框架内部。
