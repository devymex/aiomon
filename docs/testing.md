# 测试说明

## 可直接运行（无编译器）

```powershell
./ci/check-layout.ps1
```

```bash
bash ci/check-layout.sh
```

仅验证源文件/预设/UTF-8/旧版路径隔离；不是 C++ 编译、QML 加载或真实桌面测试。

使用 Python 3.9+ 执行 `python ci/check-docs.py` 检查必备文档和本地 Markdown 文件目标；不检查外部 URL 或页内锚点。GitHub Actions 当前在 Windows/Linux 执行上述静态检查和文档检查，不安装 Qt、不编译，也不声称桌面或打包通过。

## 独立目录构建

WSL/Linux 可显式运行 `bash tools/check-standalone-linux.sh`：只复制本工程源码（排除工具安装、构建产物和个人预设）到 `.local/tests/standalone-*/source/`，在旁边重新配置并编译完整 GUI 与后台，然后在无显示变量且 GUI 插件不可用的环境下运行后台测试。独立副本及构建证据保留在该目录，不读取外层旧版文件；这不代表已测试安装包或真实桌面。

## 编译后 Qt Test

`aiomon-unit-tests`：遍历1970–2099全部1560个月、42格/周一开头/日期连续/月内天数，闰年、跨年边界、补班优先级、二进制单位及非有限百分比。

`aiomon-config-tests`：默认值、经纬度/域名/时区校验、中文空格路径、完整 `--data-dir` 路径隔离、原子往返与更高版本保留；另覆盖损坏/类型错误/超长 JSON，以及写锁竞争和非法配置不得覆盖旧文件、成功重试清除旧错误。临时目录在项目 `.local/tests/`，不碰用户配置。均带 `headless;unit` 标签。

`aiomon-services-tests`：固定时钟/HTTP/存储替身，覆盖独立持久限流、失败也限流、重启/回拨/换Key与城市、429/Retry-After、旧数据保留、损坏归一化缓存拒写、保存失败禁止请求、DPAPI/0600、计数差分/设备重置与默认路由。QtHTTP测试仅连接127.0.0.1，验证重定向不跟随、超大响应、停滞超时和上下文析构取消；不访问真实供应商、不使用用户Key。日志测试验证轮转与锁。详见单测源码，不能理解为所有平台系统API均已有替身/完整夹具。

风图集映射测试遍历 16 方位及 `none`/`vrb` 与 0–17 级的组合，核对风级范围取上限、大小写/空白和无效数据独立占位。GUI 测试检查图集透明边界、圆环/数字中心、单双位数字大小、四个主方向的箭头、实际裁切渲染，以及实况/三日/小时所有位置使用同一 PNG。

`aiomon-cli-tests` 为无界面子进程集成测试：移除显示变量并指定不存在的 GUI 插件，核对 info、JSON、路径隔离/只读诊断、损坏配置保留、有限采样与非法参数。这能发现 CLI 意外初始化 GUI 的问题，但不替代链接依赖检查。

Windows 另有 `aiomon-windows-disk-tests`：在当前测试机枚举真实驱动器，核对每次采样的容量与系统 API、目标排序和盘符切换；容量与吞吐可独立有效。它不要求每个卷都存在 PDH LogicalDisk 读写计数器，也不代表已覆盖所有磁盘硬件。

服务测试还覆盖当前天气解析、独立缓存恢复/持久限流、失败保留和更新时间语义，不以预报替代实况。Windows 完整启用 GUI 测试时当前共有 6 个 CTest 测试目标；Linux 不包含 Windows 专用目标。

## 可选 QML 加载冒烟

完整GUI构建时显式配置 `-DAIOMON_BUILD_GUI_TESTS=ON`，或Windows `tools/build-windows.ps1 -GuiTests`。`aiomon-panel-tests` 实际加载同一QML资源、绘制窗口、核对42格和四档缩放、反复开关设置不发退出信号，并测试设置校验/保存/清除Key、无数据占位、演示无网络、字体加载和DST重复/缺失小时展示。退出时结束采集线程。默认关闭；headless不查找/构建/执行此测试。它不启动真实应用入口，不覆盖托盘和单实例端到端行为，也不是旧版截图像素比较。

设置刷新测试使用固定时钟和合成 HTTP，核对底部仅保留“刷新数据”及“关闭”、按钮位置与实际点击，同时覆盖重新获取当前浏览年份的假期、天气一小时限流、自动检查仍复用假期缓存，以及手动刷新仍遵守假期 Retry-After。

设置窗口测试还覆盖窗口模态属性、没有最大化/最小化按钮、固定尺寸，以及“请求置顶”开关来回切换后对话框仍可见且标志不变；打开后的定位只由可见事件触发，不因置顶开关重新定位。

无显示环境可显式以 `QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software` 执行此测试，只能标为资源/渲染辅助冒烟，不能声称 Windows 或 GNOME 桌面行为验收通过；完整功能和Qt Quick Test交互覆盖仍待补齐。

在独立仓库根目录可分别复现 Linux 辅助检查（GUI 编译完成后）：

```bash
cmake --preset linux-debug -DAIOMON_BUILD_GUI_TESTS=ON
cmake --build --preset linux-debug
env -u DISPLAY -u WAYLAND_DISPLAY QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ctest --test-dir build/linux-debug --output-on-failure -L gui
# 仅存在可用 Wayland 会话时运行；WSLg 结果须单列：
env QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software ctest --test-dir build/linux-debug --output-on-failure -L gui
```

最新功能批次见 [功能报告](validation/full-features.md)，早期构建结果见 [构建验证报告](validation/m0-toolchain-build.md)，安装前历史保留在 `validation/m0-bootstrap.md`，不倒写历史结果。

### 固定天气布局预览

Windows Release 构建中可导出合成数据截图：

```powershell
$env:AIOMON_WEATHER_PREVIEW = Join-Path (Get-Location) 'build/weather-layout-preview.png'
try {
    ./tools/build-windows.ps1 -Preset windows-release -GuiTests
} finally {
    Remove-Item Env:AIOMON_WEATHER_PREVIEW -ErrorAction SilentlyContinue
}
```

布局测试注入固定时刻 `2027-12-25T10:15:30Z`、地点“北京海淀”和假 Key，仅使用 `DemoHttp`。截图中的时间不是实际测试日期。它核对地点/更新时间、当前/三日等尺寸与精确位置、小时栏 `y=390`、日历位置和缩放；还覆盖磁盘仅标签可点击及保存行为。截图是本地生成物，不提交 `build/`。

## 无网络演示

`aiomon --demo --data-dir <新的空目录>`，必须明显显示“演示数据”。运输层没有QNetworkAccessManager，采集全为合成值；08/10时缺失点刻意留空。演示写入隔离缓存及`.demo-only`，常规启动/sync拒绝把它当真实数据。Linux请选择原生文件系统空目录。可用于固定布局/曲线人工检查，但不作为真实供应商/系统采集证据。

## 本地部署冒烟（不替代干净机器）

Windows先用 `tools/package-windows.ps1 -SkipBuild -StageOnly` 创建明确不可分发的本地目录，再执行 `tools/smoke-windows.ps1 -Executable <stage>/aiomon.exe -VerifyLocalQt`。脚本仅创建和关闭自己的进程；临时目录有有效合成年度缓存且无天气Host/Key，避免供应商请求。检查PE GUI子系统、主面板实际显示、第二次启动应答、原生ToolWindow/无AppWindow、正常退出，以及已加载Qt6运行库来自stage。精简PATH和移除QT_PLUGIN_PATH/QML_IMPORT_PATH可额外排除SDK环境，但仍是开发机，不是干净机器；不计数托盘图标、不重启Explorer、不替用户验收视觉任务栏。

Linux用 `python3 tools/smoke-linux-package.py dist/<package>.deb`：不安装，只校验tar所有者/模式及文件白名单并解包，在无显示、无GUI插件环境运行包内CLI三次采样，不打印IP等原始诊断。Python仅开发/打包验证使用，运行Aiomon不需要。

早期开发批次曾把源码和包内可执行文件哈希清单保存在 `.local/validation/final-source-sha256.json`；它不随独立仓库检出，也不代表最新源码。后续验证应记录对应 Git 提交、工具链和实际命令；未冻结源码的开发证据不等于正式可追溯发行。

## 人工门槛

必须另外验证 Windows 任务栏无按钮、单托盘与恢复、置顶/拖动/透明/DPI、多屏、休眠与退出；真实Ubuntu GNOME/Wayland的测试独立进行。截图必须固定数据、背景、DPI和缩放，与用户确认的旧版基准逐元素比较。不将 offscreen、WSLg 或纯编译记录为目标桌面通过。
