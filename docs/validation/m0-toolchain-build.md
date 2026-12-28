# M0 工具链安装与双端构建验证（2026-12-24）

## 结论与边界

已获用户安装授权，Windows/WSL 依赖安装完成；两端 Debug 后台测试、完整 GUI 编译通过，并执行了独立源码副本构建与 QML 加载冒烟。**M0 仍未通过**：缺少用户确认的旧版视觉基准及最低目标系统验证。本报告不是功能完成、像素一致、真实桌面或可交付安装包的证明。

本批新增源码、脚本、文档及本地产物均位于 `aiomon/`；根计划不变。既有六个旧版修改文件保持原有修改状态，未读取真实本地凭据、旧缓存或私人日志。没有提交代码。

## 实际环境

| 项目 | 实测值 |
| --- | --- |
| 宿主 | Windows 11 Pro，10.0.26300，x86_64 |
| MSVC | Build Tools 2022 17.14.47 / 17.14.38010.16；编译器 19.44.35230.0；工具目录 14.44.35207 |
| Windows SDK | 10.0.26100.0 |
| Windows Qt | 6.10.2，官方 MSVC2022 x64 动态库，位于 `.local/Qt/6.10.2/msvc2022_64` |
| Windows 构建工具 | CMake 4.5.1；Ninja 包 1.13.2，实际版本 `1.13.2.git.kitware.jobserver-pipe-1` |
| Linux | WSL 3.0.5.0 / WSL2，Ubuntu-26.04，Ubuntu 26.04.1 x86_64；源码位于 `/mnt/c` |
| Linux 构建工具 | GCC 15.2.0；CMake 4.2.3；Ninja 1.13.2 |
| Linux Qt | 6.10.2；Base `6.10.2+dfsg-7`，Declarative `6.10.2+dfsg-3`，Wayland `6.10.2-4` |

Windows Build Tools 安装退出码 0，vswhere 确认完整、可启动且无需重启；Qt 工具实际运行成功。Linux 安装 160 个新包并为依赖更新 `dpkg`、`gcc-16-base`、`libatomic1`、`libgcc-s1`、`libstdc++6`，`dpkg --audit` 无输出。没有执行全量 upgrade、发行版升级、更换软件源或修改系统 PATH。安装方式、Qt 支持范围和传输校验说明见 [ADR 0001](../decisions/0001-developer-toolchain.md)。

## 已执行与结果

下列命令以 `aiomon/` 为工作目录；WSL 通过 `wsl.exe -d Ubuntu-26.04 -- ...` 调用。测试全部为本地测试，不向天气或节假日供应商联网。

| 检查 | 命令/证据 | 结果 |
| --- | --- | --- |
| 最终静态与脚本检查 | `ci/check-layout.ps1`、PowerShell Parser、逐个 `bash -n` | 55 个项目文件检查通过，项目 PowerShell 与四个 Bash 脚本语法通过 |
| Windows 无界面配置/编译/测试 | `./tools/build-windows.ps1 -Preset windows-headless-debug` | 3/3 CTest 目标通过，5.74 秒 |
| Windows 完整 GUI 配置/编译/测试 | `./tools/build-windows.ps1 -Preset windows-debug -GuiTests` | 4/4 通过，13.14 秒；其中 GUI 冒烟 8.58 秒 |
| Linux 无界面配置/编译/测试及完整 GUI 编译 | `bash ci/check.sh` | 后台 3/3 通过，最新一次 1.45 秒；GUI 编译成功 |
| Linux 独立源码副本 | `bash tools/check-standalone-linux.sh` | 仅复制本工程，完整 GUI/CLI 编译成功，后台 3/3 通过，0.84 秒 |
| Linux 离屏 QML | 见 testing.md，`offscreen` + software，移除 DISPLAY/WAYLAND_DISPLAY | 1/1 通过，0.46 秒总耗时 |
| WSLg Wayland QML | `QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software ctest --test-dir build/linux-debug --output-on-failure -L gui` | 1/1 通过，0.43 秒总耗时；不是 GNOME 验收 |
| QML 静态检查 | Windows Qt 6.10.2 `qmllint`，导入本地 Qt QML 目录 | 无警告，退出 0 |
| 双端 CLI 有限采样 | `sample --count 3 --interval-ms 1000 --data-dir .local/<平台>-cli --json` | 首次 CPU 无效且为 null；后续 CPU 差分有效；内存/系统卷容量有效；退出 1 表示部分能力未实现 |
| CLI 链接依赖 | Windows `dumpbin /dependents`；Linux `ldd` | Qt 依赖仅 Core，无 Gui/Qml/Quick/Widgets；Windows Debug 另依赖调试版 C++ 运行库 |
| 纯后台依赖发现 | 两端 headless CMakeCache | `AIOMON_BUILD_GUI=OFF`，无 Gui/Qml/Quick/Widgets 的包目录项 |
| Windows 二进制子系统 | `dumpbin /headers build/windows-debug/aiomon.exe` | x64，subsystem 2（Windows GUI）；不代表无任务栏按钮已验收 |

独立副本证据位于 `.local/tests/standalone-2wvXco/`，源码与构建目录并列，不复制 Qt SDK、个人预设、构建产物或外层旧版目录。后台测试移除显示变量并使用不存在的 GUI 插件，仍正常执行。所有测试数据写入本工程 `.local/`，不碰真实用户配置。

QML 冒烟加载真实资源、检查 500×522 初始逻辑尺寸、42 个实际日期格及 1.0/1.25/1.5/2.0 几何缩放；设置窗口连续打开/关闭三次，不触发退出信号，模型销毁时采集线程正常结束。此测试不执行真实应用入口，因此不证明托盘、单实例、持久化和 Explorer 恢复正确。

## 已知诊断与未覆盖项

- Linux GUI 配置输出 Qt QML 插件目标不存在的 CMake 警告（如 `Qt6::qtquick2plugin`）；未屏蔽或视作零警告。动态 QML 模块实际加载与冒烟通过，插件部署/干净系统完整性仍须后续核查，尚未断言警告根因。
- Windows 配置提示可选 Vulkan 头文件缺失；未安装额外 Vulkan SDK。当前完整编译与 GUI 冒烟通过，不表示 Vulkan 后端通过。Windows 的 pthread 探测失败后 `Found Threads: TRUE`，配置成功，不作为构建失败。
- 尚未测试 Release、发布包、干净机器、Windows 10 最低版本、Linux 原生文件系统检出、真实 Ubuntu GNOME 50/Wayland。
- 尚未人工验收任务栏无按钮/单托盘、Explorer 重启、隐藏恢复、置顶/拖动、不同 DPI、多屏/休眠、窗口位置、长期运行与性能预算。
- 缺少当前 Rainmeter 脱敏截图、系统 DPI、皮肤 Scale 与字体测量/确认；不把固定逻辑尺寸冒烟当作像素级复刻通过。
- 网络、磁盘吞吐、天气/假期联网服务、缓存/限流、凭据管理、曲线历史与完整设置尚未完成，不伪造有效零值。

安装前的状态保留在 [m0-bootstrap.md](m0-bootstrap.md)。后续先完成视觉基线确认及 Windows 实际应用桌面验证，再按计划推进其他阶段。
