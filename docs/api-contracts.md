# 天气与节假日接口契约

2026-12-24 核对公开文档；2026-12-28 按当前实现补充实况接口与更新时间语义。以下描述本项目使用的接口契约，不表示已用真实 Key 联调；供应商权限、额度、TLS 端到端可用性仍待明确验证。不读取或导入旧版本地配置。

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

供应商字段仅作为纯文本展示，不执行HTML；每个字符串截断至256字符。当前、三日、小时三个端点各自缓存、限流和处理失败，一个失败不撤销其他端点成功。每次尝试至少间隔 3600 秒，失败也限流，重启或更换城市/Key 不绕过。保留缓存并按各自端点显示“缓存”，没有匹配日期不展示为今天。

地点旁的“更新”时间取上述天气端点中有成功数据的最大 `fetchedAt`，按城市时区显示；这是成功获取时间，不是实况 `validTime` 或预报有效时间。读取缓存、失败和限流跳过不刷新它；无成功数据时显示“尚未更新”。实况有效时间和缓存状态在悬浮提示中单独说明。文件与持久限流格式见 [数据格式](data-formats.md)。

## Timor

```text
GET https://timor.tech/api/holiday/year/<正在浏览的年份>/
```

不发送天气Key。要求 `code=0`、非空对象 `holiday`，键为MM-DD，对应合法本年日期，每项 `holiday` 为布尔、`name` 为字符串。`true` 为休，`false` 为补班，补班覆盖周末着色。空对象/未公布/失败不记为已知年度。成功缓存按年复用；网格相邻年的已有缓存可读，但不主动请求。

## 共同请求边界

传输超时20秒、绝对期限22秒、响应最多1 MiB，失败不输出响应体/认证头/底层可能敏感异常。429及其他返回的 Retry-After 支持非负秒数和HTTP日期，取服务器要求与本地间隔的较晚者。超时/取消释放请求；上下文销毁时用QPointer防止同步abort/finished回调访问正在析构的服务。供应商接口不自动重试，下一次按持久限流调度。

单测包含合成响应、固定时钟/存储替身；QtHTTP测试只连接127.0.0.1，检查重定向不跟随、超大响应、停滞超时和取消，不联系供应商。
