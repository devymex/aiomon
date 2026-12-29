# 天气与节假日接口契约

2026-12-24 核对公开文档；2026-12-28 按当前实现补充实况接口与更新时间语义；2026-12-29 核对并接入 GeoAPI 城市查询。以下描述本项目使用的接口契约，不表示已用真实 Key 联调；供应商权限、额度、TLS 端到端可用性仍待明确验证。不读取或导入旧版本地配置。

## 和风天气

专属 HTTPS Host由用户填写，默认空。Key仅在 `X-QW-Api-Key`，绝不放 URL。禁重定向，使用Qt正常TLS验证，无忽略证书选项。API文档：

- https://dev.qweather.com/docs/api/weather/weather-daily-forecast/
- https://dev.qweather.com/docs/api/weather/weather-hourly-forecast/

请求纬度/经度舍入到2位，保留配置原精度：

```text
GET https://<host>/weather/v1/current/<lat>/<lon>?localTime=true&lang=zh
GET https://<host>/weather/v1/daily/<lat>/<lon>?days=3&localTime=true&lang=zh
GET https://<host>/weather/v1/hourly/<lat>/<lon>?hours=24&localTime=true&lang=zh
```

仅200且JSON对象继续解析。每日读取 `days[]` 中 `forecastStartTime`（带偏移时刻，转城市日期）、`temperatureMin/Max.{value,unit}`、`daytime/nighttime.condition.{text,code}`、`wind.scale/direction.compass`、`humidity`、`precipitation.probability`、`astro.sunrise/sunset`。至少3天、不重复日期、最低不大于最高，温度有限且[-150,100]、单位必须°C。昼夜条件文字为空则拒绝本批日预报。不存在的可选湿度/概率等不编造。

当前天气直接读取响应对象的 `validTime`、`temperature.{value,unit}`、`condition.{text,code}`、`wind.scale/direction.compass` 及可选的 `humidity`、`precipitation.probability`。时间必须包含 Z 或明确 UTC 偏移，温度与比例边界同小时预报，天气状况文字不能为空。归一化后至多一条；缺失、无效或请求失败时不以小时/三日预报代替当前实况。

小时读取 `hours[]` 的 `forecastTime`、`temperature.{value,unit}` 及同类天气条件；没有明确Z/偏移的时刻拒绝；温度范围和单位同每日。原始湿度/降水概率为0–1，转换为百分数，超范围或类型错误拒绝。小时按绝对时刻去重/合并，不按模糊的本地时刻覆盖。未知图标显示—，风向按16方位旋转，`vrb/none`为圆点。

供应商字段仅作为纯文本展示，不执行HTML；每个字符串截断至256字符。当前、三日、小时三个端点各自缓存、调度和处理失败，一个失败不撤销其他端点成功。自动检查每次尝试至少间隔 3600 秒，失败也计时，重启或更换城市/Key 不重置该自动间隔。点击底部更新时间属于强制刷新，跳过本地 3600 秒间隔，同时重取当前浏览年份的假期，但仍遵守服务器 Retry-After。强制刷新的一轮在途请求合并重复点击；各接口的跨进程锁仍有效。保留缓存并按各自端点显示“缓存”，没有匹配日期不展示为今天。

底部“更新”时间取上述天气端点中有成功数据的最大 `fetchedAt`，按城市时区显示；这是成功获取时间，不是实况 `validTime` 或预报有效时间。读取缓存、失败、地名查询和限流跳过不刷新它；无成功数据时显示“尚未更新”。实况有效时间和缓存状态在悬浮提示中单独说明。文件与持久限流格式见 [数据格式](data-formats.md)。

## 和风 GeoAPI 地名

文档：https://dev.qweather.com/docs/api/geoapi/city-lookup/ 。使用相同的专属 Host、`X-QW-Api-Key` 及请求安全边界；注意查询参数的顺序为**经度,纬度**，两者舍入至两位，配置仍保留原精度。

```text
GET https://<host>/geo/v2/city/lookup?location=<lon>,<lat>&number=1&lang=zh
```

要求 HTTP 200、JSON 对象且 `code="200"`，`location` 为非空数组（至多20条）。读取首项 `name` 与 `adm2`，以 `adm2 + name` 显示；上级城市为空或 `name` 已以上级城市开头时只显示 `name`，避免“北京北京”。名称只按纯文本展示，非空、至多128字符且不含换行/控制字符；不使用返回的 `tz` 修改用户时区。

仅点击“获取地名”或关闭设置时缺少当前配置的地名才发起查询（演示模式另用合成数据）。请求中禁用查询按钮、合并重复请求；成功缓存，失败保留同配置下已有的名称，旧配置的在途响应不能更新新配置界面。无额外本地一小时等待，仍持久保存并遵守服务器 Retry-After；天气及假期的限流不变。

## Timor

```text
GET https://timor.tech/api/holiday/year/<正在浏览的年份>/
```

不发送天气Key。要求 `code=0`、非空对象 `holiday`，键为MM-DD，对应合法本年日期，每项 `holiday` 为布尔、`name` 为字符串。`true` 为休，`false` 为补班，补班覆盖周末着色。空对象/未公布/失败不记为已知年度。成功缓存按年复用；网格相邻年的已有缓存可读，但不主动请求。

## 共同请求边界

传输超时20秒、绝对期限22秒、响应最多1 MiB，失败不输出响应体/认证头/底层可能敏感异常。429及其他返回的 Retry-After 支持非负秒数和HTTP日期；自动请求取服务器要求与本地间隔的较晚者，手动请求可跳过本地间隔但不能提前于服务器要求。超时/取消释放请求；上下文销毁时用QPointer防止同步abort/finished回调访问正在析构的服务。供应商接口不自动重试，自动检查按持久调度记录等待，显式手动刷新可提前重试非服务器等待的失败。

服务以 `requestFailed(kind, message)` 发出安全错误；GUI 控制器在所有在途请求完成后合并同轮错误，通过单个模态窗口展示失败接口与原因，自动与手动请求均覆盖。HTTP 状态0显示网络/超时提示，其他非200显示状态码，JSON/业务解析失败显示固定安全文案；旧坐标在途请求失败不影响新坐标界面。手动请求因缺少配置、本地存储失败或 Retry-After 被拒绝时同样给出提示。CLI 保持 JSON 状态输出，不弹窗。

单测包含合成响应、固定时钟/存储替身；QtHTTP测试只连接127.0.0.1，检查重定向不跟随、超大响应、停滞超时和取消，不联系供应商。
