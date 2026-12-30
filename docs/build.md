# Kaelo 构建与验证

[返回首页](../README.md) · [使用指南](guide.md) · [性能测试](performance.md) · [源码和界面参考](#源码和界面参考)

## 离线构建

使用带「使用 C++ 的桌面开发」、Windows SDK、CMake 和 Ninja 的 Visual Studio x64 环境。在项目目录打开 PowerShell。

```powershell
.\scripts\build.ps1
```

默认构建发布程序，输出 `dist\Kaelo.exe` 和 `dist\Kaelo.exe.sha256`。首次验证或需要完整测试时使用以下命令。

```powershell
.\scripts\build.ps1 -Test
```

### 合成镜像

生成测试镜像与校验清单，默认输出到 `build\sample`。脚本会拒绝覆盖已有同名文件，可用 `-OutputDirectory` 指定新的目录。

```powershell
.\scripts\sample.ps1
.\build\recovery_test.exe .\build\sample\Kaelo-FAT16.img .\build\sample-output
```

第二条命令需要先构建测试程序，输出目录必须尚不存在。快速扫描和深度扫描分别写入 quick 和 deep。

### 专项测试

在已构建测试目标并生成测试镜像后，可单独验证检测与预览功能。在可用 `ctest` 的开发者 PowerShell 中执行以下命令。

```powershell
ctest --test-dir build --output-on-failure -R "^(assessment|preview)"
.\build\ui_test.exe --assess 1180 788
.\build\ui_test.exe --assess 820 530
.\build\ui_test.exe --preview 1180 788 .\build\sample\Kaelo-FAT16.img
.\build\ui_test.exe --preview 820 530 .\build\sample\Kaelo-FAT16.img
```

「程序配置」的专项测试使用临时目录保存启动偏好。TRIM 检测会只读查询当前系统，切换及 UAC 结果均由模拟接口提供。

```powershell
ctest --test-dir build --output-on-failure -R "^(preferences|launch|trim)$"
.\build\ui_test.exe --settings 1180 788
.\build\ui_test.exe --settings 820 530
```

## 验证范围

[性能记录与复测方法](performance.md)包含 25 万条模拟结果的交互耗时、长文本排版和内存数据的深度扫描基准。

在 Windows x64 Release 构建下，已分别验证 NTFS、FAT、文件特征扫描、可恢复性检测、预览、恢复写入和界面交互。合成 FAT16 镜像的 4 份快速恢复文件和 3 份深度恢复文件均通过原始样本 SHA-256 校验，源镜像未变。界面截图由 EUI-NEO 在隐藏的 OpenGL 窗口中渲染，首页使用模拟磁盘，结果和预览来自合成镜像及内存样本。

本次改版在隐藏窗口中检查了选择器、键鼠操作、弹窗隔离、筛选与连续预览、恢复确认和记录。还在 125% 和 150% 模拟缩放下检查了分区选择、文件勾选和预览往返。选择器及恢复记录截图使用演示路径，配置页使用模拟状态。未实测实盘扫描、跨盘写入、UAC 提权、跨屏切换、网络共享、拔盘、坏扇区或断电。

`--assess` 使用内存样本验证状态筛选、抽样证据、查看可读片段和保留勾选的选择性恢复。写入验证仅使用临时目录中的合成文件。

### 界面检查

从项目根目录运行以下专项检查。`--render` 依赖上面生成的 `build\sample\Kaelo-FAT16.img`。`--pages` 用模拟分区和会话记录检查数据恢复、恢复记录与使用帮助，覆盖列表滚动、切换记录与筛选跳转。`--about` 单独检查「关于程序」页的布局、权限、记录与导航，保留系统剪贴板内容。`--scroll` 在隐藏窗口中创建 25 万条模拟结果，验证滚轮、滑块拖动、勾选和筛选。`--render` 还会检查弹窗键鼠交互，截图保存在 build 目录。

```powershell
.\scripts\build.ps1 -Target ui_test
.\build\ui_test.exe
Push-Location build
try {
    .\ui_test.exe --pages 1180 788
    .\ui_test.exe --pages 820 530
    .\ui_test.exe --about 1180 788
    .\ui_test.exe --about 820 530
    .\ui_test.exe --scroll 1180 788
    .\ui_test.exe --scroll 820 530
    .\ui_test.exe --wrap
    .\ui_test.exe --scale 1024 640 125
    .\ui_test.exe --scale 820 530 150
    .\ui_test.exe --render 1180 788 .\sample\Kaelo-FAT16.img
    .\ui_test.exe --render 820 530 .\sample\Kaelo-FAT16.img
} finally { Pop-Location }
```

## 源码和界面参考

- [扫描与恢复接口](../src/recovery.hpp) · [Windows 存储读写](../src/recovery.cpp) · [文件系统解析](../src/ntfs.cpp) · [FAT 系列](../src/fat.cpp) · [深度扫描](../src/carve.cpp) · [可恢复性检测](../src/assessment.cpp) · [预览](../src/preview.cpp)
- [启动入口](../src/main.cpp) · [启动权限](../src/launch.hpp) · [程序配置](../src/settings.hpp) · [共享偏好](../src/preferences.cpp) · [TRIM 检测与切换](../src/trim.cpp)
- [界面入口](../src/ui.cpp) · [数据恢复](../src/home.hpp) · [恢复记录](../src/history.hpp) · [使用帮助](../src/support.hpp) · [控件和图标](../src/controls.hpp) · [插图](../src/illustrations.hpp) · [预览控件](../src/viewer.hpp) · [文件选择器](../src/file_picker.hpp) · [后台目录读取](../src/browser_model.hpp) · [弹窗](../src/dialogs.hpp) · [会话和后台任务](../src/session.hpp) · [测试](../tests)
- 随附 [EUI-NEO](../third_party/EUI-NEO) 源码，取自本地 AutoBackup 的依赖副本。[第三方许可](../licenses)同时内嵌在「关于程序」页面。
- 亮色界面参考 [MsaGen](https://github.com/print-yuhuan/MsaGen)、[AstigLab](https://github.com/print-yuhuan/AstigLab)、[MeasImport](https://github.com/print-yuhuan/MeasImport)、[InspectLog](https://github.com/print-yuhuan/InspectLog) 和 [AutoBackup](https://github.com/print-yuhuan/AutoBackup)。
