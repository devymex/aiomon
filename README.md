# Aiomon

基于 Qt 6 / C++20 的独立桌面面板，提供时钟、日历、系统监控和天气。源于拾日面板重构，运行不依赖 Rainmeter、Lua、PowerShell 或旧版配置。Windows 开发脚本使用 PowerShell，Linux 开发脚本使用 Bash。

源码仓库：[devymex/aiomon](https://github.com/devymex/aiomon)。本仓库根目录就是应用工程根目录；以下命令均在根目录执行，不需要外层工程。

**首版功能已接入已验收布局，当前为开发阶段版，不是正式发行版。** Windows/WSL 构建、测试和实际采集结果及尚未完成的桌面/部署项目分别记录，见 [验收追踪](docs/acceptance.md) 和 [功能验证报告](docs/validation/full-features.md)。用户已确认界面；不要求重复认可，也不把认可扩大为 DPI/托盘/Ubuntu 等全部项目通过。

## 已写入的代码

- 独立 CMake 目标与 Windows/Linux Debug/Release、双端 headless 预设。
- 42 格日期网格、1970–2099 年导航、补班优先级、二进制单位格式化。
- Windows/Linux CPU、物理内存、卷容量/吞吐、默认路由网卡/IP/速率，设备选择与120点有界曲线，无效状态留空。
- 无 GUI 的 `info/sample/paths/check-config/sync` CLI，无密钥默认配置、独立凭据、隔离路径、原子存储、文件锁与受限轮转日志。
- Qt Quick 双栏、时钟/月历、假期/补班、当前天气/三日预报、地点与更新时间、16方位风向、小时预报曲线/断点/DST提示、完整设置与归因。
- 异步天气/假期服务，独立持久限流、离线缓存与失败保留；不导入旧 Key，不因换城市或 Key 绕过限流。
- Windows 托盘/窗口位置恢复、Linux无托盘恢复、单实例、独立采集线程、隔离且明确标注的无网络演示。
- Windows 解压包与 Ubuntu `.deb` 打包脚本；许可下载未完成时拒绝生成可分发 Windows ZIP，干净环境与真实目标桌面另行验收。

## 构建与验证

```bash
git clone git@github.com:devymex/aiomon.git
cd aiomon
```

源码要求 Qt 6.8+、CMake 3.25+、Ninja 和 C++20 编译器；实际验证工具链为 Qt 6.10.2。首次开发请先按 [开发指南](docs/development.md) 安装依赖，再执行：

```powershell
# 使用已授权安装的本地 Qt/CMake/Ninja，自动发现 MSVC（不改系统 PATH）：
./tools/build-windows.ps1 -Preset windows-headless-debug
./tools/build-windows.ps1 -Preset windows-debug -GuiTests
```

```bash
cmake --preset linux-headless-debug
cmake --build --preset linux-headless-debug
ctest --preset linux-headless-debug --output-on-failure
cmake --preset linux-debug
cmake --build --preset linux-debug
```

静态检查入口为 `ci/check-layout.ps1` 与 `bash ci/check-layout.sh`；完整检查入口为 `ci/check.ps1` 与 `bash ci/check.sh`，缺依赖时失败，不把静态检查冒充编译。

`python ci/check-docs.py` 检查必备文档与本地 Markdown 文件链接。GitHub Actions 当前只自动执行源目录静态检查和文档检查，不表示完成 Qt 编译、运行或发布验收。

## 开发运行（编译后）

Windows 开发运行须让匹配的 Qt DLL 位于进程 PATH；例如在专用开发终端执行 `$env:PATH = "$(Resolve-Path .local/Qt/6.10.2/msvc2022_64/bin);$env:PATH"`，再运行以下命令。这只影响该终端，不是部署方案；Debug 产物不可作为发布包。

```text
build/windows-debug/aiomon.exe --data-dir .local/windows-dev
build/windows-debug/aiomon-cli.exe info --data-dir .local/windows-cli --json
build/windows-debug/aiomon-cli.exe sample --count 3 --interval-ms 1000 --data-dir .local/windows-cli --json
build/windows-debug/aiomon-cli.exe paths --data-dir .local/windows-cli --json
build/windows-debug/aiomon-cli.exe check-config --data-dir .local/windows-cli --json
# 下列命令明确联网，只有填好真实配置后手动执行；自动测试不会调用：
build/windows-debug/aiomon-cli.exe sync --data-dir .local/windows-dev --json
# 全合成数据，无网络；目录必须为新的空目录：
build/windows-debug/aiomon.exe --demo --data-dir .local/demo-new
```

Linux CLI 使用 `build/linux-headless-debug/aiomon-cli`。WSL GUI/凭据请选择支持0600权限的Linux文件系统数据目录；DrvFs不支持时明确拒绝，不放宽凭据权限。`sample` 以最终样本判定退出码0/1；首个差分样本为null，不伪造有效零值。除显式 `sync` 外的诊断命令不访问供应商。不要把真实Key写进源码或普通配置；天气参数在设置中手动填写，见 [使用说明](docs/user-guide.md)、[接口契约](docs/api-contracts.md) 和 [数据格式](docs/data-formats.md)。

发布构建：`tools/build-windows.ps1 -Preset windows-release -GuiTests`、`bash tools/package-linux.sh`；Windows打包为 `tools/package-windows.ps1`。工具链和许可未就绪时脚本失败且不冒充完成包。当前未承诺Windows最低版本、Ubuntu原生桌面或无开发套件环境已通过。

## 文档与参与

- [文档索引](docs/README.md)：使用、架构、接口、存储与平台行为。
- [贡献指南](CONTRIBUTING.md) / [安全策略](SECURITY.md)。
- [变更记录](CHANGELOG.md) / [发布清单](docs/releasing.md)。
- [独立仓库管理约定](docs/repository.md)：目录、分支和迁移后的工作方式。

## 许可

应用源码采用 [MIT](LICENSE)。Qt、天气图标及数据服务的授权要求见 [第三方声明](THIRD_PARTY_NOTICES.md)。源码仓库可独立管理，不表示当前本地二进制部署目录已经满足对外分发条件。
