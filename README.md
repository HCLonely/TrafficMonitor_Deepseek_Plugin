# DeepseekUsage TrafficMonitor plugin

TrafficMonitor plugin for showing DeepSeek API cost and balance.

## Display Items

- `DeepSeek Daily Cost`: today's usage cost.
- `DeepSeek Monthly Cost`: current month usage cost.
- `DeepSeek Flash Cost`: current month Flash cost.
- `DeepSeek Pro Cost`: current month Pro cost.
- `DeepSeek Balance`: account balance from the official DeepSeek API.

The tooltip includes balance state, daily/monthly cost, model cost, and token totals when usage data is available.

## Configuration

Open TrafficMonitor's plugin manager, select `Deepseek Usage`, then click the options button. The plugin settings window can save:

- DeepSeek API Key
- DeepSeek platform usage token
- refresh interval in seconds
- refresh interval in seconds

The plugin stores these values in `DeepseekUsage.ini` next to `DeepseekUsage.dll`. Environment variables are also supported and are read before the config file.

```ini
api_key=sk-...
usage_token=...
refresh_interval_seconds=60
```

Environment variable names:

- `DEEPSEEK_API_KEY`
- `DEEPSEEK_USAGE_TOKEN`
- `DEEPSEEK_USAGE_CONFIG`

Refresh interval is clamped to `30` through `86400` seconds. After saving options, TrafficMonitor reports `OR_OPTION_CHANGED`; the next data request uses the new interval and refreshes immediately.

`api_key` is used for the official DeepSeek balance endpoint:

```text
GET https://api.deepseek.com/user/balance
Authorization: Bearer <api_key>
```

`usage_token` is the platform token described in `参考.txt`: log in to `platform.deepseek.com`, open DevTools, and evaluate:

```js
JSON.parse(localStorage.userToken).value
```

Usage cost is fetched from the same cost endpoint used by the DeepSeek platform frontend:

```text
GET https://platform.deepseek.com/api/v0/usage/cost?month=<m>&year=<y>
Authorization: Bearer <usage_token>
```

The plugin does not call the amount endpoint and does not display token/request usage. It only displays how much money was spent.

## Build

```powershell
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Install

Copy `build\DeepseekUsage.dll` to TrafficMonitor's `plugins` directory. If you use a config file, copy `DeepseekUsage.ini` to the same directory as the DLL, then restart TrafficMonitor and enable the display items in plugin/display settings.
