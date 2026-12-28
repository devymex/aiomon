# 架构

```text
aiomon (QApplication/QML) ─┬─ aiomon_services ─ aiomon_core
aiomon-cli (QCoreApp) ────┤
                         └─ aiomon_platform ─ aiomon_core
```

- `core` 只使用 Qt Core：日期网格、年度边界、假期优先级、纯文本与二进制单位格式化。
- `services` 使用Qt Core/Network，提供路径、配置、独立凭据、原子存储/文件锁、枚举式安全日志、API归一化与DataService。HTTP、墙钟、JSON存储可注入；QtHTTP限流/响应大小/取消与供应商解析分离。
- `platform` 由CMake选择Windows/Linux实现。采集CPU、物理内存、卷容量/吞吐、默认路由网卡/IP/速率；用CounterRate处理首次、设备身份、回退与长间隔，不猜测未知设备映射。
- GUI 的 `SystemSampler` 在工作线程创建自己的采集器和一秒定时器；只向 GUI 线程发送快照，退出时停止事件循环并等待线程退出。同一个采样器不会重入。
- GUI时钟每秒更新，小时模型/指针每分钟刷新，不维持高帧率动画；指标历史最多120点。DashboardController把归一化服务数据转为纯文本QML模型，月历使用系统日期、天气使用城市时区；测试可注入墙钟。
- CLI只用QCoreApplication，不链接GUI。info/sample/paths/check-config只读且不访问供应商；只有显式sync使用同一DataService写缓存/限流/日志。

Qt Test 测试使用 QCoreApplication。`AIOMON_BUILD_GUI=OFF` 时，Gui/Qml/Quick/QuickControls2/Widgets 的查找、链接及 QML 资源处理都位于关闭的 CMake 分支，不会引入 GUI 插件。

`--demo` 使用DemoCollector和完全无网络的DemoHttp，与正常数据目录强隔离；QML显著标明演示，普通GUI/sync拒绝演示标记目录。接口注入也用于HTTP/存储/时间/DST/QML测试。不把旧版TSV/Lua/PowerShell作为新工程依赖。

窗口生命周期集中于GUI main：数据目录锁+QLocalServer单实例、QSystemTrayIcon、窗口恢复及平台请求。Qt负责Explorer原生图标重建，应用每5秒检查托盘宿主；Linux无宿主保持可见恢复入口。Qt高DPI逻辑坐标配合Windows可用区域钳制；Wayland尊重合成器，不自行实现强制定位/置顶协议。是否满足所有真实桌面行为，以人工测试为准。
