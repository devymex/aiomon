# M0 启动批次报告（2026-12-24）

> 本报告记录授权安装依赖之前的启动批次，不是当前工具链状态。之后用户已授权安装，双端依赖及 Debug 构建/测试已完成；结果见 [后续报告](m0-toolchain-build.md)，不能倒写为本批次曾经运行过。

## 结论

完成环境盘点、独立项目骨架、后台/窗口原型和源参数脱敏快照。**M0 未过门槛**：两端开发工具链均缺失，无法配置/编译/运行 Qt Test；没有用户确认的实际视觉截图。M1及部分M2功能仅先写入原型，不代表跳过前序验收。

## 环境与保护

Windows 11 Pro build26300 x86_64；WSL3.0.5.0/WSL2 Ubuntu26.04.1 x86_64。准确版本与 apt 候选见 development.md，候选不代表安装。没有安装、升级环境或使用管理员权限。

开工已有修改：README.md、旧版Dashboard.inc、Dashboard.lua、使用说明.txt、tests/Test-Rainmeter.ps1、tests/test_dashboard.lua；refac_plan.md已存在且未跟踪。全部保留，只新增 `aiomon/`。未读取真实 Settings.local.inc、密钥或缓存。

## 实际执行

| 命令/检查 | 结果 |
| --- | --- |
| `git status --short` / 原有文件差异阅读 | 完成，保护既有修改 |
| Windows `Get-Command`、CIM、常见工具目录/VS Installer检查 | 没有发现所需工具链 |
| `wsl.exe --status` / `wsl.exe -l -v` | 确认WSL2发行版 |
| WSL `cat /etc/os-release` / `uname -m` / 工具和dpkg查询 | Ubuntu26.04.1 x86_64，开发工具未安装 |
| WSL `apt-cache policy cmake ninja-build g++ qt6-base-dev qt6-declarative-dev` | 仅读本地索引，候选已记录，没有 apt update/install |
| `./tools/import-visual-reference.ps1 -SourceDirectory ../ShiriCalendar` | 导入4个布局源、282个视觉定义；未导入私密设置 |
| `./ci/check-layout.ps1` | 通过：文件/源输入/UTF-8/预设/旧版运行依赖静态检查 |
| WSL `bash aiomon/ci/check-layout.sh`（仓库根目录） | 通过：Linux静态布局与依赖检查 |
| `./ci/check.ps1` | 失败/阻塞：Required tool not found: cmake，未进入configure/build/test |
| WSL `bash aiomon/ci/check.sh`（仓库根目录） | 失败/阻塞：command -v cmake，未进入configure/build/test |
| `git diff --check` | 既有跟踪差异无空白错误；新版另用静态检查，未将未跟踪文件误作已检查 |

## 未测试/限制

- C++/QML尚未经过实际编译或加载，可能仍有编译/运行缺陷，不作为可运行交付物。
- Windows真实采集、透明、任务栏、托盘、Explorer重启、辅助窗口、DPI等全部未测试。
- Linux后台及GUI均未编译，WSLg未运行；Ubuntu原生GNOME/Wayland完全未验收。
- GUI曲线区域为空、天气为缺失占位，无天气后台/真实key/网络请求；网络/磁盘吞吐显式无效。
- 凭据权限/日志轮转/模拟模式/完整缓存、窗口位置恢复、性能预算与30分钟/2小时稳定性观察未实现或未测。
- Qt具体版本和最低Windows支持版本尚未冻结；字体、渲染差异、物理DPI与基准截图未确认。

## 下一步

1. 用户确认是否允许安装Windows与WSL所需开发依赖，确定Qt小版本/编译器并记录。
2. 执行双端headless测试与完整GUI构建，修复实际问题；验证只检出本目录也可独立配置。
3. 获取用户确认的当前旧版运行截图和DPI/Scale，冻结视觉基线，再按M1/M2逐步校准/实现；不宣布M4或Linux桌面支持完成。
