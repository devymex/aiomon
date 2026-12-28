# Third-party notices

使用 Qt 6 Core、Network、Gui、Qml、Quick、QuickControls2、Widgets（动态链接）；本机工具链 6.10.2。Qt 版权归 The Qt Company Ltd. 及其贡献者，所用开源模块适用 LGPL-3.0（或其提供的其他授权选项），随附原版许可文本及 Qt 官方 SBOM 的第三方版权/许可信息。Qt 对应源码：https://download.qt.io/archive/qt/6.10/6.10.2/ 和 https://code.qt.io/ 。使用兼容 ABI 的替换动态库不受本程序限制，本程序无反向工程限制；MIT 应用源码和构建步骤随项目公开提供。打包前仍需检查实际插件/编译选项与各第三方义务；未完成干净环境验证不宣称正式发行。

**当前开发状态：Qt许可下载因上游429未完整，以上“随附”是分发要求，不是现有目录完整性的声明。** Windows脚本要求完整清单与校验通过才创建ZIP；`-StageOnly`仅用于本地部署验证，标记不可分发。还需按实际部署清单完成第三方及Microsoft运行库再分发条款审查。

日期行为和界面参数参考拆分前的拾日（ShiriCalendar）实现，保留 `ShiriCalendar contributors` 的 MIT 版权声明。独立仓库仅保留脱敏的视觉定义快照 `docs/reference/`，不要求旧版代码作为构建或运行依赖。

QWeather Icons v1.8.0 © 2021 QWeather 和风天气，MIT。字体与原版许可位于 `assets/fonts/`，嵌入程序资源，不安装到系统字体目录。来源：https://icons.qweather.com/ 。其他字体使用操作系统已有字体，不分发 Microsoft 字体。

天气数据来源：https://developer.qweather.com/attribution.html ；假期来源：https://timor.tech/api/holiday 。用户自行提供 API 账户/密钥并遵守供应商条款/额度；本项目不转售或捆绑数据权限。

Windows 包可包含 Microsoft Visual C++ Redistributable 的可再发行运行库，版权归 Microsoft Corporation，按 Visual Studio 许可中的 Redistributable Code 条款分发；不包含编译器。Windows 系统 DLL 不打包。Linux 包由 Ubuntu 包管理器提供 Qt/系统运行库，对应版权声明由依赖包安装。

当前工程不包含真实 API key、用户缓存或旧版凭据。打包采用文件白名单，不复制 `.local/`、开发配置、测试数据或 PDB。

