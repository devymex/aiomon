# 开发指南

## 从全新检出开始

```bash
git clone git@github.com:devymex/aiomon.git
cd aiomon
```

本目录就是独立仓库根目录，不需要旧版 Rainmeter 仓库、配置、工具链目录或生成文件。所有命令都从这里执行。开发前阅读 [贡献指南](../CONTRIBUTING.md)，目录及 Git 约定见 [仓库管理](repository.md)。

## 依赖与支持范围

| 项目 | 源码要求 | 已验证工具链 |
| --- | --- | --- |
| Qt | 6.8+；Core、Network、Test，GUI 另需 Gui、Qml、Quick、QuickControls2、Widgets | 6.10.2 动态链接 |
| CMake / Ninja | CMake 3.25+、Ninja | Windows 4.5.1 / 1.13.2；WSL 4.2.3 / 1.13.2 |
| Windows 编译器 | C++20，MSVC 2022 x64 | MSVC 19.44、Windows SDK 10.0.26100 |
| Linux 编译器 | C++20，GCC 或兼容编译器 | WSL Ubuntu 26.04、GCC 15.2 |

最低版本表示源码接口下限，不代表每个版本组合均已测试。Windows 10 1809 x64 是暂定最低目标，实际桌面验证在 Windows 11；WSL/WSLg 不等同于 Ubuntu 原生 GNOME/Wayland 验收。详见 [验收追踪](acceptance.md)。

Python 3 仅用于可选的开发工具引导、文档检查和 Linux 打包验证，不是应用运行依赖。依赖安装必须由开发者明确执行，CMake/测试不会静默安装软件、升级系统或修改软件源。

风向/风级图标为项目自绘的透明 PNG 矩阵，实况、三日预报及小时预报共用同一裁切组件。图集规格和可选生成工具的构建命令见 [风图集说明](../assets/weather/README.md)，正常应用构建使用已提交的图像，不需要重新生成。

## Windows：安装、构建与测试

1. 安装 Visual Studio 2022 Build Tools 的“使用 C++ 的桌面开发”、MSVC x64 工具及 Windows SDK。
2. 安装 CMake、Ninja 和 Qt 6.10.2 的 MSVC 2022 x64 SDK；不要混用 MinGW Qt 与 MSVC。
3. 如需项目内隔离安装 CMake/Ninja，可在已有 Python 3 的终端执行：

```powershell
python -m venv .local/tooling
./.local/tooling/Scripts/python.exe -m pip install -r tools/requirements-windows.txt
# 可选：从 Qt 官方仓库安装已验证版本到 .local/Qt/，需明确允许下载：
./tools/install-qt-windows.ps1
```

已有 Qt 时无需重新下载。向构建脚本传入 SDK 路径即可；省略 `-QtRoot` 时默认查找 `.local/Qt/6.10.2/msvc2022_64`：

```powershell
./tools/build-windows.ps1 -Preset windows-headless-debug -QtRoot 'C:/Qt/6.10.2/msvc2022_64'
./tools/build-windows.ps1 -Preset windows-debug -GuiTests -QtRoot 'C:/Qt/6.10.2/msvc2022_64'
./tools/build-windows.ps1 -Preset windows-release -GuiTests -QtRoot 'C:/Qt/6.10.2/msvc2022_64'
```

脚本通过 vswhere 自动发现 MSVC，并仅向当前进程临时导入编译器、Qt 和工具路径，结束时恢复环境，不改系统 PATH。CMake/Ninja 可来自 `.local/tooling/Scripts` 或已有 PATH。也可在 MSVC 开发终端设置 `CMAKE_PREFIX_PATH` 后直接使用 CMake 预设；个人路径不要写入已提交的预设，必要时使用忽略提交的 `CMakeUserPresets.json`。

开发运行需让 Qt DLL 可见，以下仅改变当前 PowerShell 终端：

```powershell
$env:PATH = 'C:/Qt/6.10.2/msvc2022_64/bin;' + $env:PATH
./build/windows-debug/aiomon.exe --demo --data-dir .local/demo-new
./build/windows-debug/aiomon-cli.exe info --data-dir .local/windows-cli --json
```

演示目录须为新的空目录。不要将开发 PATH 当作部署方案，也不要把 Debug 产物当发行包。Windows PowerShell 如无法正确显示中文脚本输出，可使用 PowerShell 7；仓库文本统一为 UTF-8。

## Linux：安装、构建与测试

优先在 Linux 原生文件系统中检出。针对提供足够新 Qt 的 Ubuntu，可先人工审查并执行：

```bash
sudo bash tools/install-linux-deps.sh --refresh
cmake --preset linux-headless-debug
cmake --build --preset linux-headless-debug
ctest --preset linux-headless-debug --output-on-failure
cmake --preset linux-debug -DAIOMON_BUILD_GUI_TESTS=ON
cmake --build --preset linux-debug
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ctest --test-dir build/linux-debug --output-on-failure
```

旧发行版的软件源可能不满足 Qt 6.8，安装脚本不会升级发行版来解决。使用单独安装的 Qt 时设置 `CMAKE_PREFIX_PATH`。GUI 还需匹配版本的 QtQuick/Controls QML 运行模块及平台插件；完整包名见安装脚本。`bash ci/check.sh` 构建 headless 和 GUI，但只执行后台测试；GUI 测试需如上显式启用。

离屏测试不是目标桌面验收；Wayland 测试仅在可用会话中显式运行。当前 `.deb` 脚本依赖 Ubuntu 26.04 的 Qt 6.10.2/GCC 15 运行库，不能视为通用 Linux 包。Python 3 用于生成打包元数据，使 DrvFs 权限不会污染包内所有者/模式；应用运行不依赖 Python。

## 数据与安全隔离

- 开发和测试使用 `.local/<环境>` 下的独立目录；`--data-dir` 覆盖配置、凭据、缓存、日志及实例锁。不指定时使用当前用户的 QStandardPaths 目录。
- 自动测试不使用真实 Key，不请求天气/节假日供应商；HTTP 传输测试只访问 `127.0.0.1`。真实 GUI 配置了供应商后会自动请求，预览请使用 `--demo`。
- Windows 凭据使用当前用户 DPAPI；Linux 凭据要求 0600 和正确所有者。WSL 凭据及演示目录请选择支持 Unix 权限的 Linux 文件系统，不能通过放宽检查来兼容 DrvFs。
- 不复制个人配置、缓存和 `.local/` 到源码仓库；忽略规则不能代替提交前审查。

测试详情及固定天气预览见 [测试说明](testing.md)，分发步骤见 [发布清单](releasing.md)。

## 历史验证资料

初次工具链安装选择见 [ADR 0001](decisions/0001-developer-toolchain.md)，安装前盘点与实际版本见 [启动记录](validation/m0-bootstrap.md) 和 [构建报告](validation/m0-toolchain-build.md)。这些文档描述 2026-12-24 在外层工程中开发时的环境，不是新开发者必须复现的机器状态。后续验证按批次记录在 [功能验证报告](validation/full-features.md)，不倒写历史结果。
