# ADR 0001：开发工具链与安装隔离

日期：2026-12-24。状态：已选择安装方案，编译验证结果以 validation/ 下报告为准。

## 决策

- 双端选择 Qt **6.10.2**：Ubuntu26.04发行版提供此版本，Windows从Qt官方在线仓库取得同一补丁版本的MSVC2022 x86_64包。不自动追随当前最新Qt。
- Windows使用MSVC2022的C++桌面构建组件和Windows SDK。通过微软签名的VS17发布通道bootstrap安装；不安装完整Visual Studio IDE。
- Windows CMake4.5.1、Ninja Python包1.13.2只装入 `.local/tooling` 虚拟环境；Qt SDK只解压到 `.local/Qt/6.10.2/msvc2022_64`，不写系统PATH、不安装字体。
- Python仅用于开发依赖引导，不是Aiomon运行依赖。原始aqtinstall在本机Python3.15下因扩展缺少预编译轮子而失败，因此不要求aqtinstall；`install-qt-windows.ps1` 从Qt官方HTTPS仓库下载清单与归档、匹配官方传输校验值，并使用Windows自带tar解包。SHA-1仅用作Qt公布的传输校验，不替代签名或发布包审计。
- Linux使用Ubuntu官方apt包。安装脚本只安装开发/运行依赖，不做全量upgrade或更改软件源、发行版、桌面会话；apt为解决依赖进行的必要包更新须在安装结果中记录。
- CMake项目仍声明最低Qt6.8/CMake3.25，表示源接口下限，不表示所有较低版本已经测试。当前实际验证版本须单独冻结记录。

## 支持范围

Qt6.10官方文档列MSVC2022、Windows10 1809+/Windows11；本项目以Windows10 1809 x86_64作为暂定最低目标，但仅能对实际测试过的系统报告通过。Ubuntu26.04不在该页列举的受测发行版中，必须以本项目编译及真实GNOME/Wayland验收为准，不能用Qt文档或WSLg代替。

参考：https://doc.qt.io/qt-6.10/supported-platforms.html。

## 可重复入口

安装必须人工授权后显式执行，不由CMake/CI自动触发：

```powershell
python -m venv .local/tooling
./.local/tooling/Scripts/python.exe -m pip install -r tools/requirements-windows.txt
./tools/install-qt-windows.ps1
# 安装MSVC后，自动发现VS并只向本进程导入开发环境：
./tools/build-windows.ps1 -Preset windows-headless-debug
./tools/build-windows.ps1 -Preset windows-debug -GuiTests
```

```bash
sudo bash tools/install-linux-deps.sh --refresh
bash ci/check.sh
```

真实凭据、用户Qt路径、工具归档、安装日志与构建产物不提交。Qt库的部署许可证和运行库仍须在M6按实际包审计；安装了开发SDK不意味着已经有可分发应用。
