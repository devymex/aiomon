# 视觉参考

`source-layout.json` 是早期从旧版工作区 INI/INC 导入的**视觉定义快照**，保留了全部 Meter/Style 的原始表达式，包括当时的磁盘容量/读写分行修改。文件哈希仅用于追溯导入时的源文件，不代表截图已验收，也不是当前 Qt 布局的完整规格；最新调整见 [视觉基线](../visual-baseline.md)。

该资料只用于开发对照，构建、应用及测试均不读取旧目录或此 JSON。源样式沿用项目 MIT 许可，版权见 `../../LICENSE`。未导入 `Settings.local.inc`、真实 key、缓存、接口 Host、IP 或日志。

维护者可显式运行 `tools/import-visual-reference.ps1 -SourceDirectory <旧皮肤目录>` 更新快照；此导入不是新版构建/运行的前置条件。

尚缺：用户确认的当前实际运行截图、系统 DPI、Rainmeter 缩放、字体测量及固定数据对照截图。不能把仓库旧 preview 当作确认过的基准。
