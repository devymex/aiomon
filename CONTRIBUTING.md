# 贡献指南

## 开始之前

Aiomon 是独立的 Qt 6 / C++20 工程，仓库根目录即构建根目录。先阅读 [开发指南](docs/development.md)、[架构](docs/architecture.md) 和 [验收边界](docs/acceptance.md)。普通缺陷和功能建议通过 [GitHub Issues](https://github.com/devymex/aiomon/issues) 提交；安全问题遵循 [安全策略](SECURITY.md)，不要公开贴出凭据。

## 开发约定

- 从最新 `main` 创建短期主题分支，通过 Pull Request 合并；不在日常协作中强推 `main`。
- 保持现有 C++/QML 风格，遵循 `.editorconfig` 和 `.clang-format`；文本使用 UTF-8、LF。
- `core` 不引入 GUI；平台实现分别置于 `src/platform/windows` 和 `src/platform/linux`；不要重新引入旧版脚本或外层目录依赖。
- 界面布局变更须同步 QML 几何断言与视觉基线；缓存/配置/API 变化须同步格式、接口及版本兼容说明。
- 使用 `.local/` 下的独立数据目录；HTTP/时间/存储测试优先使用已有替身。测试不能依赖真实 Key、供应商配额或个人机器路径。
- 新增第三方资源或依赖必须记录来源、版本和许可，保留版权；不得提交工具链、二进制部署目录或用户数据。

## 提交前验证

无需 Qt 的检查：

```powershell
./ci/check-layout.ps1
python ci/check-docs.py
```

Linux 对应 `bash ci/check-layout.sh`。完整 Windows 检查：

```powershell
./tools/build-windows.ps1 -Preset windows-release -GuiTests
```

Linux 构建与离屏测试见 [开发指南](docs/development.md)，各测试覆盖范围见 [测试说明](docs/testing.md)。提交或 PR 中列出实际执行的命令、系统/Qt 版本、结果和未测边界；不能把静态 CI、WSLg 或离屏渲染称为真实桌面验收。

```bash
git diff --check
git status --short
git diff --cached --stat
git diff --cached
```

检查暂存内容中没有凭据、IP/个人路径诊断、日志、工具下载及生成文件。截图只使用合成数据。修改用户可见行为时更新 [变更记录](CHANGELOG.md)，新增文档加入 [文档索引](docs/README.md)。

## Pull Request 内容

说明目的、相关 issue、主要行为变化、测试结果与兼容性影响。视觉变更附固定演示数据截图及 DPI/缩放信息；平台相关变更注明另一平台是否实际验证。贡献按仓库 [MIT 许可](LICENSE) 提供，不改变第三方原有许可。
