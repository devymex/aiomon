# 发布清单

## 当前状态

源码版本号为 `0.1.0`，当前仍为开发阶段，尚无正式发行验收。独立提交源码不要求捆绑 Qt 运行库，但须保留源码与资源的许可声明。二进制发布另有以下门槛；当前 Qt 许可集合不齐、干净目标机器等项目未完成，不能分发本地 stage。

## 源码与版本准备

1. 从干净的独立检出开始，记录 `git rev-parse HEAD`；确保没有未提交的功能变更或私人文件。
2. 更新 `CHANGELOG.md`、使用说明、接口/数据格式及验收记录。版本变化同时核对 `CMakeLists.txt`、`tools/package-windows.ps1` 和 `tools/package-linux.sh` 中的版本字符串。
3. 运行源目录和文档检查、受影响平台完整构建与测试，记录系统、Qt/编译器版本、命令和结果。不以 GitHub 静态 CI 代替编译测试。
4. 提交前审查凭据、个人路径/IP、日志、缓存、工具归档与许可；源码归档只从已审查的 Git 提交生成，不打包整个工作目录。

## Windows 二进制

```powershell
./tools/build-windows.ps1 -Preset windows-release -GuiTests
# 上游允许且人工审查后补齐许可；失败就停止，不绕过门禁：
./tools/fetch-qt-licenses.ps1
./tools/package-windows.ps1 -SkipBuild
```

脚本要求完整 Qt 许可清单及校验一致才生成 ZIP。清单通过仍不代替实际部署的 Qt 模块、插件、SBOM、对应源码获取方式和 Microsoft 运行库再分发审查；详见 [第三方声明](../THIRD_PARTY_NOTICES.md)。

许可未齐时只可创建本地检查目录：

```powershell
./tools/package-windows.ps1 -SkipBuild -StageOnly
./tools/smoke-windows.ps1 -Executable '<stage>/aiomon.exe' -VerifyLocalQt
```

`-SkipBuild` 只用于刚刚验证过、与待发布提交一致的产物；全新检出不能省略构建。使用外部 Qt SDK 时向构建及打包命令传 `-QtRoot <SDK>`。保留 `NOT-FOR-DISTRIBUTION.txt`，不要通过删除标记来“转正”。

正式发布前还要在无开发 SDK 的干净目标 Windows 中验证 Qt/QML/插件、HTTPS/TLS、单实例、任务栏/托盘恢复、DPI/多屏、位置恢复、休眠/退出和长期运行。最低系统版本及签名状态必须如实说明。

## Linux 二进制

```bash
bash tools/package-linux.sh
python3 tools/smoke-linux-package.py dist/<package>.deb
```

当前只面向脚本声明的 Ubuntu 26.04 amd64 依赖组合。结构、所有者/模式、白名单和解包 CLI 通过，不等于安装或真实 GNOME/Wayland 通过。必须另测干净目标机安装、启动、桌面恢复、升级及卸载；不要宣传为任意发行版通用包。

## 最终发行

- 完成 [验收追踪](acceptance.md) 中与目标平台相关的发布门槛，记录仍有限制而不是隐藏失败。
- 从冻结的源码提交重新生成产物，记录提交、工具链、许可清单和 SHA-256；确认包内没有凭据、开发配置、测试数据及 PDB。
- 审查后再创建版本标签和 GitHub Release，附源码定位、变更、安装/卸载步骤、数据目录、签名状态、校验值和已知限制。
- 不给未完成门槛的快照打稳定标签；开发预览如需外发也不能豁免许可义务。
