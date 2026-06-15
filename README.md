# DeepseekUsage TrafficMonitor 插件

用于 TrafficMonitor 的 DeepSeek 费用与余额显示插件。

## 显示项

- `DeepSeek Daily Cost`：今日花费。
- `DeepSeek Monthly Cost`：本月花费。
- `DeepSeek Flash Cost`：本月 Flash 模型花费。
- `DeepSeek Pro Cost`：本月 Pro 模型花费。
- `DeepSeek Balance`：DeepSeek 官方 API 返回的账户余额。

主显示项只显示花费金额或余额，不显示 token 用量。

## Tooltip

鼠标悬停 Tooltip 会显示：

- 余额与可用状态。
- 今日花费、本月花费。
- Flash / Pro 本月花费。
- Flash / Pro token 总量与命中缓存 token 数。

其中花费来自 `/api/v0/usage/cost`，token 用量来自 `/api/v0/usage/amount`。

## 配置

在 TrafficMonitor 插件管理器中选择 `Deepseek Usage`，点击选项按钮可配置：

- DeepSeek API Key。
- DeepSeek 平台 usage token。
- 刷新频率，单位为秒。

插件会把配置保存到 `DeepseekUsage.dll` 同目录下的 `DeepseekUsage.ini`。也可以使用环境变量，环境变量优先于配置文件。

```ini
api_key=sk-...
usage_token=...
refresh_interval_seconds=60
```

刷新频率会限制在 `30` 到 `86400` 秒之间。保存设置后，TrafficMonitor 会收到 `OR_OPTION_CHANGED`，下一次请求会立即使用新配置。

## 接口

余额接口使用官方 DeepSeek API：

```text
GET https://api.deepseek.com/user/balance
Authorization: Bearer <api_key>
```

花费接口使用 DeepSeek 平台前端接口：

```text
GET https://platform.deepseek.com/api/v0/usage/cost?month=<m>&year=<y>
Authorization: Bearer <usage_token>
```

Tooltip token 用量接口：

```text
GET https://platform.deepseek.com/api/v0/usage/amount?month=<m>&year=<y>
Authorization: Bearer <usage_token>
```

`usage_token` 获取方式：登录 `platform.deepseek.com` 后打开浏览器 DevTools，执行：

```js
JSON.parse(localStorage.userToken).value
```

插件不提供 host 和 path 配置项，接口地址固定为上述 DeepSeek 官方与平台地址。

## 构建

```powershell
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## 安装

把 `build\DeepseekUsage.dll` 复制到 TrafficMonitor 的 `plugins` 目录，然后重启 TrafficMonitor，并在插件或显示设置中启用需要的显示项。
