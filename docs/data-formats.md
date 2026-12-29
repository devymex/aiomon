# 数据格式与安全边界

## 路径与隔离

GUI/CLI 使用相同组织名/应用名 `Aiomon`，由 QStandardPaths 选择当前用户的配置、缓存、本地数据目录。`aiomon-cli paths --json` 显示实际路径（包含私人路径，分享前脱敏）。`--data-dir` 将所有配置、凭据、缓存、日志、单实例锁放在一个指定根目录。缺失配置使用无密钥默认值，不读取旧版文件、不自动导入。

## 普通配置 v1

`config.json` 是 UTF-8 JSON 对象，最大 64 KiB，`schemaVersion` 必须为数字 1。字段：

| 字段 | 含义 / 范围 |
| --- | --- |
| scale | 应用缩放，0.75–2.0 |
| alwaysOnTop | 请求置顶，布尔值；不保证 Wayland 合成器接受 |
| cityName | 兼容旧配置保留的文本，非空、最多128字符；GUI 忽略此手工显示名，实际地名来自 GeoAPI 缓存，不提供编辑入口 |
| latitude / longitude | 有限数值，[-90,90] / [-180,180]，保留输入精度 |
| timeZone | 有效 IANA 时区 ID |
| qWeatherHost | 空或合法和风子域名，不含协议/端口/路径 |
| monitorDrive / networkInterface | 默认空（系统卷/默认路由），或显式卷/挂载点及网卡名；磁盘通过面板标签切换并保存，网卡在设置中选择 |
| backgroundOpacity | 0–1，背景 alpha，不改变文字透明度 |
| restoreWindowPosition / windowX / windowY | Windows 位置恢复标志及有限整数坐标；Wayland 不强设全局位置 |

缺失可选字段按默认值补齐；缺失/未知 schemaVersion、字段类型不匹配、损坏、超长、非法值会报错，保持原文件。GUI 停止启动以避免退出时覆盖；CLI check-config 只读且返回3。写入用 QSaveFile 原子提交及 `config.json.lock`；锁失败或写失败不覆盖已有文件。未知普通配置字段目前忽略，保存时不保留，不作未来版本迁移承诺。

## 独立凭据 v1

详见 [ADR 0002](decisions/0002-credentials-and-storage.md)。路径名仍为 `credentials.json`，但 **Windows 文件是 DPAPI 二进制密文，不是明文 JSON**。解密后的结构、Linux 文件结构为：

```json
{"schemaVersion":1,"key":"由用户填写，不提供示例真值","revision":"非敏感随机版本标识"}
```

最大文件32 KiB；Key 为0–4096个不含空白/控制字符的可打印 ASCII，空表示未配置。修改/清除 Key 推进 UUID revision，不持久化 Key 的散列或将它写入天气缓存身份。普通设置只返回 `keyConfigured` 和 revision，不返回 Key。

Windows 用当前用户 DPAPI、禁止交互保护/解密；默认存放当前用户目录，自定义目录也仍为密文，但用户需确保目录 ACL 不允许别人篡改/删除。Linux 使用0600普通文件，校验所有者为当前 euid，通过 O_NOFOLLOW 拒绝符号链接；组/其他人权限、可执行位或不属当前用户时拒绝读取。目录应为当前用户私有目录，DrvFs 不支持所需权限时应使用 Linux 原生目录，不放宽校验。两端均拒绝凭据符号链接，原子写并使用独立文件锁。

两个文件不是跨文件事务：先安全保存明确更改的 Key，再保存普通设置；若后者失败，保留旧普通设置并明确提示 Key 已单独保存。损坏凭据不会被“留空保留”覆盖，必须显式输入新值或勾选清除。不会自动回退到旧 Rainmeter Key。

## 业务缓存 v1

每个 JSON 文件最多1 MiB。天气文件名为 `current-<identity>.json` / `daily-<identity>.json` / `hourly-<identity>.json`，地名为 `city-<identity>.json`；identity 为坐标（未舍入）、城市时区、Host、revision 的非敏感规范 JSON 的 SHA-256，不包含 Key。假期为 `holiday-<year>.json`。

公共字段：`schemaVersion=1`、`kind`、`identity`（天气身份或假期年份字符串）、`attemptedAt`、`fetchedAt`（仅有成功时存在）、`nextAttempt`（均为UTC Unix秒）、`data`、`error`（固定安全文案）、`source`（QWeather/Timor）。请求前保存尝试时间；失败只更新错误，保留最近成功数据/成功时间。无成功数据时 `data=[]`。

归一化记录：

- 三日：`date` ISO日期、`min/max` 摄氏温度、`day/night`、`sunrise/sunset`；最多30条，日期不重复。
- 天气条件：`text/icon/wind/power` 字符串（最多256字符），可选 `humidity/pop`（百分数0–100）。缺失条件不生成天气内容。
- 小时：条件字段及 `time`（绝对 UTC ISO时刻）、`temp`；按瞬间排序/去重，最多96条，仅保留城市今天起到未来3天。新结果同瞬间覆盖旧结果，保留今日已获取预报；旧缓存乱序也会在展示前排序，不合并夏令时的不同瞬间。
- 当前：条件字段及 `time`（接口 `validTime` 的 UTC 时刻）、`temp`；至多1条，不与小时预报混合。使用 `/weather/v1/current/{latitude}/{longitude}`，保留最近成功实况及成功获取时间；失败不以预报代替。
- 地名：`name` 为合并后的只读显示名，非空、最多128字符、不含换行/控制字符；至多1条。没有成功结果时为空数组。启动只读取匹配缓存，不因读取而联网查询；GUI 不再使用普通配置中的旧手工名称。
- 假期：`date`、`holiday` 布尔值、`name`，最多366条。空年度结果不是成功，未知安排不等同于无假期。

读入校验版本、身份、数据类型、边界与重复记录；损坏/新版本文件保留且拒绝更新该文件，并提示先备份后移走。不会把旧城市数据标为新城市，不把旧日期挪成今天。相邻日历年份只读已有有效缓存，不额外请求。

## 独立持久限流 v1

`current-attempt.json`、`daily-attempt.json`、`hourly-attempt.json`、`city-attempt.json` 和 `holiday<year>-attempt.json` 包含 `schemaVersion/attemptedAt/nextAttempt`，响应可补 `retryAfter`（UTC Unix秒）。调度按接口，不按城市/Key；换配置、重启、手动刷新不删除记录。天气自动检查在尝试后至少等待3600秒；年度假期失败自动等待至少86400秒；地名查询无额外本地间隔。点击更新时间强制请求天气及当前年份的假期，可跳过本地普通间隔，但所有请求都遵守服务器 Retry-After。成功年度缓存不自动重复下载。`nextAttempt` 仍表示自动调度的最早时间，不是禁止手动请求的统一截止时间。

端点锁 `<ledger>.lock` 从尝试写入前持有到响应保存完成，防止同类重叠和 GUI/CLI 并发请求；另一个接口不受其失败影响。先落盘限流再发送；无法保存则不请求。时钟回拨时等待原 nextAttempt，不重置。损坏限流拒绝请求，不能靠覆盖损坏状态绕过限流。原子缓存提交失败会提示；即使成功数据未保存，尝试记录仍保留。不存在自动备份/降级迁移；v1字段不兼容变化须提升版本并另立迁移决策。

## 诊断与日志

日志 `logs/aiomon.log` 是 JSONL，仅允许代码内枚举事件、端点名、状态码、UTC时间；无自由文本入口，不收集认证头、URL、响应、路径、城市、IP或接口。单文件256 KiB，保留一个 `.1`，总计至多512 KiB（不含瞬态锁）；锁竞争或日志不可写时不阻塞业务。CLI sample/info/paths/check-config 不写日志或业务状态，只有 GUI 与显式 sync 可写。

CLI JSON 外层 `schemaVersion=1`，不输出凭据；`sync` 仅输出安全状态字段，不导出缓存数据/身份/外部 metadata。`paths` 和 `sample` 是有意的本机诊断输出，包含用户所需路径/IP/接口；公开分享前须自行删去，不能当成已脱敏导出。

退出码0成功/正常限流跳过，1最终采样部分不可用或同步失败，2参数错误，3配置/凭据错误。首次差分值为 null，但 sample 以最终样本决定 partial。64位计数由 Qt JSON 序列化；JavaScript 消费者须自行处理大于其安全整数的容量值。

## 演示目录

`--demo --data-dir <新空目录>` 只用合成采集器和无网络HTTP替身，屏幕标明“演示数据”，生成 `.demo-only` 标记；普通GUI及CLI sync拒绝将此目录作为真实业务目录使用。测试临时凭据均为明显假值。演示禁止保存新天气设置，重试演示须另选新空目录。
