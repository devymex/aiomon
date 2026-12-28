# 文档索引

以下路径相对独立的 Aiomon 仓库根目录，不依赖旧版仓库。`validation/` 中带日期的资料是历史证据，不是每次修改后都自动成立的验收结论。

## 使用与参与

- [项目入口](../README.md)：功能、快速开始和当前状态。
- [使用说明](user-guide.md)：天气配置、盘符切换、窗口、诊断及恢复。
- [开发指南](development.md)：从全新检出安装依赖、构建和运行。
- [贡献指南](../CONTRIBUTING.md)、[安全策略](../SECURITY.md)、[变更记录](../CHANGELOG.md)。
- [仓库管理](repository.md)：独立根目录、分支与源码/运行数据边界。
- [发布清单](releasing.md)：源码快照与二进制分发的不同门槛。

## 设计与实现

- [架构](architecture.md)、[平台行为](platform-behavior.md)。
- [接口契约](api-contracts.md)、[数据格式与安全边界](data-formats.md)。
- [视觉基线](visual-baseline.md)、[旧版视觉参考说明](reference/README.md)。
- [ADR 0001：开发工具链](decisions/0001-developer-toolchain.md)。
- [ADR 0002：凭据与存储](decisions/0002-credentials-and-storage.md)。

## 测试与验收

- [测试说明](testing.md)、[验收追踪](acceptance.md)。
- [首版及后续功能验证记录](validation/full-features.md)。
- [初期构建验证](validation/m0-toolchain-build.md)、[安装前启动记录](validation/m0-bootstrap.md)。

历史资料中的外层 `aiomon/` 前缀、未提交状态及安装授权描述只反映当时环境；新贡献与发布均以当前仓库提交和实际执行结果为准。
