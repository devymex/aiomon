# 首版功能实现与验证记录

初始记录：2026-12-24；最新补充：2026-12-28。本报告按批次保存实际证据，不把早期测试自动扩展到后续源码。早期在外层工程 `aiomon/` 隔离开发，现作为独立应用仓库维护；不导入真实 Key 或用户缓存。

## 2026-12-28 独立仓库批次

仅按 Git 待提交源码清单导出 135 个文件，在独立根目录重新生成构建；未复制外层源码、SDK、构建缓存、部署目录或运行数据。Windows 通过显式 `-QtRoot` 和当前进程工具 PATH 复用已有开发依赖，源码输入均来自独立目录；这不代表已重新安装工具链或完成干净机器部署。

| 操作 | 本批实际结果 |
| --- | --- |
| Windows静态/文档检查 | 135个项目文件检查通过；23个Markdown文档必备清单及本地文件链接通过 |
| Windows Release重新配置/完整编译 | MSVC19.44、Qt6.10.2，6/6 CTest通过，26.15秒 |
| WSL headless Debug重新配置/完整编译 | GCC15.2、Qt6.10.2，无显示且使用无效GUI插件名，4/4 CTest通过，2.65秒 |
| WSL完整Debug GUI重新配置/完整编译 | 同上，offscreen/software环境下5/5 CTest通过，3.28秒 |

测试命令为 `tools/build-windows.ps1 -Preset windows-release -GuiTests -QtRoot <已有SDK>`、Linux headless预设，以及 `cmake --preset linux-debug -DAIOMON_BUILD_GUI_TESTS=ON` 后的构建/CTest；具体环境变量见 [开发指南](../development.md)。Linux源码仍位于DrvFs，数据/凭据测试使用支持Unix权限的临时目录；不是Linux原生文件系统检出或原生GNOME/Wayland验收。

本批补充独立仓库入口、文档索引、贡献/安全/变更/发布约定、忽略与换行规则和静态文档CI。没有修改功能行为，也没有新建正式版本标签、补齐Qt许可集合或宣称二进制可分发。下方本地部署冒烟属于先前功能批次，不计作本批重新打包结果。

## 2026-12-28 后续功能与布局批次

- Windows 磁盘容量改为每次采样通过系统 API 重新读取，容量与吞吐有效性分离；本机某些卷缺少 LogicalDisk 读写计数器，容量正常、读写留空并说明，不伪造零值。
- 仅点击盘符标签切换，显示 `C盘`/`D盘` 等、排序并自动保存，移除设置中的磁盘选择。
- 增加真实当前天气接口与独立缓存/限流/失败保留；地点高亮并显示最近成功获取时间，按城市时区格式化，当前天气不以预报代替。
- 当前与三日共用 `WeatherSlot`；标题、当前/三日和分隔线整体上移 10 个逻辑像素，日历及小时预报 `y=390` 保持原位。

| 本批操作 | 实际结果与边界 |
| --- | --- |
| Windows Qt6.10.2 qmllint | Main.qml 无诊断，退出0 |
| Windows Release完整构建与GUI测试 | 6/6 CTest通过，含新增真实Windows磁盘测试、当前天气服务与精确布局/缩放回归 |
| 本地部署及实际入口冒烟 | `package-windows.ps1 -SkipBuild -StageOnly` 与 `smoke-windows.ps1 -VerifyLocalQt` 通过；观察到Qt DLL从stage加载，不是SDK |
| 预览 | 固定合成数据导出 `build/weather-layout-preview.png`；不是当前真实天气或真实测试时刻截图 |

本批部署目录为 `dist/Aiomon-0.1.0-windows-x64-20261228-092525/`，仅存在于原开发机且禁止分发，不随独立源码检出。以上不是最新 Linux 源码或干净机器复测结论；下方 Linux/WSLg 结果仍属于 2026-12-24 批次。独立仓库管理和发布门槛分别见 [仓库管理](../repository.md) 与 [发布清单](../releasing.md)。

## 2026-12-24 初始功能批次（历史）

以下章节保留当时实现、未提交工作区和产物记录，其中“最新”“最终”均只指该批次，不表示当前独立仓库的全部状态。该阶段保持已验收界面，未触碰外层既有修改、未读取旧版真实 Key、未复制用户缓存、未访问真实天气供应商。

## 实现范围

- 双端系统采集/默认路由与手动设备选择、真实吞吐、120点有界历史及断点。
- 日期/假期、三日/小时预报、UTC/城市时区/DST、缓存与独立持久限流，异步HTTP上限/超时/取消保护。
- 完整设置/凭据/归因、Windows DPAPI与Linux0600所有者检查、枚举式安全日志及轮转。
- 保持500×522布局，补曲线/进度/图标/16方向风向、小时提示；不重新设计。
- 单实例、窗口恢复/屏幕变化、托盘可用性监听、离线无网络演示及目录标记保护。
- CLI五命令、可重复构建/打包脚本及相关文档。

## 环境

Windows11 Pro 10.0.26300 x64，MSVC19.44/VS2022，WindowsSDK10.0.26100，Qt6.10.2、CMake4.5.1、Ninja1.13.2。WSL2 Ubuntu26.04.1，GCC15.2、Qt6.10.2、CMake4.2.3、Ninja1.13.2。安装已授权；未升级发行版、未更换软件源。

## 已执行结果（功能开发过程，不代表最终全量验收）

| 操作 | 实际结果 |
| --- | --- |
| Windows Debug完整构建及CTest | 最新功能源码5/5通过，12.79秒；覆盖服务、CLI、面板及DST/凭据部分保存/损坏替换/演示拒绝真实sync |
| Windows Release完整构建及CTest | 最新功能源码5/5通过，9.12秒；同上 |
| WSL headless Debug构建/CTest | 最新功能源码4/4通过，2.59秒；QtHTTP取消、日志、存储失败、小时合并/跨日清理、端点并发等回归 |
| WSL完整Debug GUI | 编译成功，取消静态QML导入扫描后不再产生缺失Qt插件CMake目标警告；动态加载仍单测 |
| WSL离屏GUI测试 | 最新功能源码1/1通过，0.73秒，含DST、完整设置、凭据失败和演示；不等同目标桌面 |
| WSLg Wayland GUI测试 | 最新功能源码1/1通过，0.80秒，软件渲染，仅辅助显示环境 |
| WSL Release构建/后台测试 | 最新功能源码4/4通过，2.74秒；生成deb成功 |
| deb包结构/解包执行 | smoke-linux-package.py通过：root:root、目录/程序0755及文档0644、严格7文件白名单；解包CLI无显示且无GUI插件时实际采样3次，partial=false，不创建数据目录 |
| 独立源码副本 | standalone-ILzucQ/source（无外层旧版、无工具/产物）完整GUI编译及后台4/4通过，2.66秒；随后仅补演示后端拒存和更多凭据断言，主目录已最终回归 |
| Windows本地部署目录 | Qt/QML/插件、Schannel TLS后端、MSVC运行库部署成功；只生成带NOT-FOR-DISTRIBUTION标记的本地目录，无ZIP |
| Windows实际应用入口冒烟 | 最终部署目录实际GUI启动、第二次启动唤回、原生TOOLWINDOW/无APPWINDOW、正常退出、PE GUI子系统检查均通过；精简PATH且移除Qt/QML导入环境后，观察到的Qt6 DLL均来自部署目录而非SDK，CLI三次真实采样partial=false |
| QML静态检查 | Windows Qt6.10.2 qmllint检查Main.qml，无输出，退出0 |
| Windows打包门禁 | PowerShell脚本语法解析通过；缺少完整Qt许可manifest时，在创建可分发ZIP前明确失败，已实际验证 |
| Windows实际CLI 3次/1秒 | partial=false，首个CPU/速率null，后续CPU/容量/吞吐/网卡速率有效，退出0 |
| WSL实际CLI 3次/1秒 | partial=false，同样首样本null；根块设备及eth0速率有效，退出0（仅代表WSL） |
| Qt许可下载 | qtbase及部分qtdeclarative许可已保存；GitHub返回429后停止，qtsvg等未齐。manifest缺失会阻止Windows可分发ZIP |
| 旧版保护检查 | git status仍为原6个修改文件，新增aiomon/及根计划；未提交/推送 |

采样输出包含本机IP/接口/容量，故只记录有效性结论，不公开粘贴原始私人诊断。

产物目录：`dist/Aiomon-0.1.0-windows-x64-20261224-190536/`（仅本地、禁止分发）；`dist/aiomon-0.1.0-linux-amd64-20261224-190420.deb`。中途失败的staging目录保留以保护现场，不应当作可用产物。Windows部署提示未找到dxcompiler/dxil；保留警告，D3D默认后端在本机能启动，不据此承诺其他后端或干净系统正常。

最终源码/测试/CMake及三个产物共40项SHA-256记录在`.local/validation/final-source-sha256.json`。测试后的文档和验证脚本有补充，不改变已测功能源码；当前未提交，不伪造提交ID或正式发布标签。包内文档为打包时快照，最新未验收清单以本报告为准。

## 可复现命令

在aiomon/：

```powershell
./tools/build-windows.ps1 -Preset windows-debug -GuiTests
./tools/build-windows.ps1 -Preset windows-release -GuiTests
# 许可服务器允许后才手动补齐（失败立即停止，无重试循环）：
./tools/fetch-qt-licenses.ps1
./tools/package-windows.ps1
# 许可不齐时仅允许本地部署检查（禁止分发）：
./tools/package-windows.ps1 -SkipBuild -StageOnly
./tools/smoke-windows.ps1 -Executable <stage>/aiomon.exe -VerifyLocalQt
```

```bash
bash ci/check.sh
QT_QPA_PLATFORM=offscreen ctest --preset linux-debug -L gui --output-on-failure
QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software ctest --preset linux-debug -L gui --output-on-failure
bash tools/package-linux.sh
python3 tools/smoke-linux-package.py dist/<package>.deb
```

HTTP传输测试仅访问127.0.0.1；业务测试用可注入替身，默认不发送供应商请求。不用真实Key“试一下”。GUI正常运行在有配置后会按计划自动请求，因此测试启动只用临时无网络演示或测试程序。

## 已发现并修复

Windows PDH常量头/缺失Qt头、窗口lambda捕获编译错误；CLI断言仍假定吞吐未实现；限流测试边界时间多走一秒导致额外小时请求；Qt上下文destroyed触发abort同步finished的析构回调风险（新增QPointer门禁）；LinuxCPU超长间隔；手动磁盘目标静默落到父挂载点；缓存归一化类型/温度区间校验不足；小时状态误用三日状态；过期/乱序小时数据；凭据读取失败时留空覆盖风险；明确Key保存而普通配置失败的部分提交；演示缓存误用于真实sync的风险。入口冒烟脚本曾把WaitForInputIdle误当主面板就绪，过早启动第二个进程；等待实际面板显示后通过。PowerShell重定向原生stderr警告会触发Stop，部署脚本改为保留警告文本并按原生退出码判断，未隐藏部署缺失警告。

## 尚未验收/限制

1. 无真实Ubuntu26.04 GNOME50原生Wayland环境；WSLg不替代M5。
2. Windows10最低系统、无开发工具的干净机器、部署后的HTTPS/TLS/升级/卸载未验证。
3. Explorer重启、任务栏全部入口、全DPI/多屏热插拔、休眠、30分钟及2小时稳定性/资源预算未完整实测。
4. 用户已认可界面，不要求重做认可；逐像素截图/字体度量/全缩放证据仍不齐全。
5. 真实API额度/账户权限未联调；不宣称供应商连通性通过。
6. 各平台系统API替身、复杂块设备与VPN/多网卡夹具尚非全覆盖。未确认唯一映射时只显示容量。
7. Windows许可集合仍受429影响不齐全，不能视为可正式分发的ZIP；Linux包也仅结构验证，未完成目标安装。

源码/编译/自动测试/辅助显示/真实桌面/干净部署分别记录，不能把“全部功能接入”写成“全部验收通过”。
