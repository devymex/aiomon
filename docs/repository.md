# 独立仓库管理

## 仓库边界

正式源码远端为 `git@github.com:devymex/aiomon.git`，默认开发分支为 `main`。本仓库根目录直接包含 `CMakeLists.txt`、`src/`、`qml/`、`tests/` 和 `tools/`，不是再包一层 `aiomon/`。无需 Rainmeter 仓库、旧版配置、外层 README、外层忽略规则或计划文件。

早期开发位于旧工程的 `aiomon/` 子目录。拆分采用源码快照形成新的独立历史，保留 `LICENSE` 中旧版贡献者版权及第三方声明；`docs/reference/source-layout.json` 仅为脱敏视觉参考，不作为构建/运行输入。历史验证资料保留当时上下文，不导入旧版 Key、缓存或用户配置。

## 文件归属

| 路径 | 用途 | 提交策略 |
| --- | --- | --- |
| `src/`、`qml/`、`tests/` | 应用和测试源码 | 提交 |
| `data/defaults/`、`assets/` | 无密钥默认值、资源与第三方许可 | 提交并审查来源 |
| `docs/`、`ci/`、`tools/`、`.github/` | 文档、验证和开发自动化 | 提交 |
| `.local/` | 本地 SDK、开发数据、隔离测试和验证输出 | 不提交 |
| `build/`、`dist/` | 构建及打包输出 | 不提交，不用 Git 管理大二进制 |
| `CMakeUserPresets.json`、`.env*`、凭据和日志 | 个人路径或敏感数据 | 不提交 |

不将整个目录直接上传或压缩成源码发行物；先用 `git status` 和暂存差异确认范围。个人数据应放入 `.local/` 或用户标准目录，不能只靠文件名忽略保护。Git 换行规则由 `.gitattributes` 固定，第三方许可文本保留原始字节。

## 日常协作

```bash
git clone git@github.com:devymex/aiomon.git
cd aiomon
git switch -c topic/short-description
```

按 [贡献指南](../CONTRIBUTING.md) 验证后提交 PR。不要日常重写共享 `main`；建议在 GitHub 配置分支保护、评审及已启用的 CI 检查。当前 CI 仅静态检查，不是编译通过标记。

初次迁移时可由仓库所有者明确授权替换远端历史。应先保存旧远端分支，再用指定旧提交的 `--force-with-lease` 防止覆盖迁移期间的新提交；这不是以后默认允许强推的约定。迁移后已有克隆宜重新克隆，或在备份本地工作后由维护者指导切换；不要盲目 reset 丢弃个人改动。

## 独立工作目录

迁移后只在独立检出中继续开发，原外层目录作为历史工作副本保留，不再双向同步。新的检出不携带 SDK 和构建缓存，按 [开发指南](development.md) 配置依赖后重新生成；CMake 构建目录不能跨源码绝对路径复制。用户运行数据不会随 Git 迁移，也不要把它提交到新仓库。

源码提交、稳定版本标签和二进制发行是不同事件。发布须按 [发布清单](releasing.md) 记录提交、工具链、测试及许可，不能将历史机器上的通过结论直接绑定到新提交。
