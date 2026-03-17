# Real-time Chat Translation (RTT)

**中文**  
Arma Reforger 服务端模组：根据每位玩家的客户端语言，将聊天消息实时翻译后单独下发，支持 OpenAI 兼容 API（含本地 LLM、Ollama、DeepSeek 等）。

**English**  
Arma Reforger server addon: translates in-game chat in real time per player’s client language and delivers the result to each recipient. Works with any OpenAI-compatible API (local LLM, Ollama, DeepSeek, etc.).

| 项目 / Project | 作者 / Author | 许可证 / License |
|----------------|---------------|------------------|
| [GitHub](https://github.com/ViVi141/Real-time-Chat-Translation) | ViVi141（747384120@qq.com） | [Apache-2.0](LICENSE) |

---

## 功能特点 / Features

**中文**

- **按语种去重翻译**：先统计当前消息的收件人语种，每种语言只请求一次翻译，再分发给该语种的所有玩家，减少 API 调用与延迟。
- **多语种支持**：使用游戏引擎 `WidgetManager.GetLanguage` 返回的语言标识符（如 en_us、zh_cn、ru_ru、uk_ua 等），支持游戏内所有已支持语言，详见 [引擎语言标识符](docs/ENGINE_LANGUAGE_CODES.md)。
- **频道控制**：可单独开关全局、队伍、私聊频道的翻译（RTCT.JSON 中 `EnableChannelGlobal` / `EnableChannelTeam` / `EnableChannelDirect`）。
- **熔断与限流**：连续失败触发熔断，短时间内不再请求；按发送方限流，防止刷屏与滥用。
- **失败回退**：翻译超时、解析失败或接口不可用时，玩家收到原文；可配置重试次数（`MaxRetryCount`）对超时等错误自动重试。
- **缓存**：相同原文 + 源/目标语种命中缓存则不再请求接口，支持持久化到 profile 以跨重启保留。
- **配置热更**：修改 `RTCT.JSON` 后，在开启 `EnableAutoReload` 时自动重载，无需重启服务器。
- **心跳探活**：可选定时向翻译接口发送心跳，成功时自动重置熔断器，便于接口恢复后立刻恢复翻译。
- **管理员多语预览**：发送者为管理员时，可收到一条包含原文 + 中文 + 英文 + 俄语的汇总行（仅自己可见）。

**English**

- **One translation per language**: Recipients’ languages are collected first; one API request per distinct language, then the same translation is delivered to all players with that language—fewer calls and lower latency.
- **All game languages**: Uses engine language codes from `WidgetManager.GetLanguage` (e.g. en_us, zh_cn, ru_ru, uk_ua). See [Engine language codes](docs/ENGINE_LANGUAGE_CODES.md).
- **Channel toggles**: Enable/disable translation per channel (global, group, faction, vehicle, local, direct) via RTCT.JSON; same as game channel types.
- **Circuit breaker & rate limit**: Stops requesting after consecutive failures; per-sender rate limit to prevent abuse.
- **Fallback on failure**: On timeout, parse error, or API down, players receive the original message; configurable retries for transient errors.
- **Cache**: Same source + language pair is cached; optional persistence across restarts.
- **Config hot reload**: Changes to RTCT.JSON are picked up automatically when `EnableAutoReload` is on.
- **Heartbeat**: Optional periodic ping to the API; on success, the circuit breaker is reset so translation resumes.
- **Admin multi-language line**: If the sender is an admin, they get one extra line with original + Chinese + English + Russian (visible only to them).

---

## 安装 / Installation

### 方式一：Workbench 开发 / 本机测试 | Workbench / Local

**中文**

1. 将本 addon 放入你的 Arma Reforger Workbench 项目下的 `addons` 目录（或通过「添加现有项目」引用）。
2. 在 Workbench 中启用该 addon，保存并运行游戏（Listen Server 或 Client 均可）。
3. 服务端首次运行后会在 **profile 目录** 下生成 `RTCT.JSON`，按需编辑 API 地址与模型等。

**English**

1. Put this addon in your project’s `addons` folder (or add as existing project in Workbench).
2. Enable the addon in Workbench, save, and run the game (Listen Server or Client).
3. On first run, the server creates `RTCT.JSON` in the **profile** directory; edit base URL and model as needed.

### 方式二：专用服务器 | Dedicated Server

**中文**

1. 将本 addon 放入服务器的 `addons` 目录，并在服务器启动参数或配置中启用该 addon。
2. 在服务器 profile 目录下准备或生成 `RTCT.JSON`（路径通常为 `$profile:RTCT.JSON`）。
3. 确保服务器能访问你配置的翻译 API（OpenAI / 自建 LLM / 代理等）。

**English**

1. Copy the addon into the server’s `addons` folder and enable it in the server config or launch options.
2. Place or generate `RTCT.JSON` in the server’s profile directory (typically `$profile:RTCT.JSON`).
3. Ensure the server can reach your translation API (OpenAI, self-hosted LLM, or proxy).

### 配置文件位置 / Config location

**中文**  
配置文件为**服务端**使用的 `RTCT.JSON`，路径为引擎 profile 下的 `RTCT.JSON`。客户端不生成、不读取该文件；语言由客户端在进房或发消息时通过 RPC 上报服务端。

**English**  
Config file is `RTCT.JSON` on the **server** (in the engine profile). Clients do not read or write it; they report their UI language to the server via RPC on join or when sending messages.

---

## 配置说明 / Configuration (RTCT.JSON)

| 配置项 / Key | 类型 / Type | 默认 / Default | 说明 (中) | Description (EN) |
|--------------|-------------|----------------|-----------|------------------|
| **OpenAIBaseUrl** | string | `http://127.0.0.1:11434/v1` | 翻译 API 根地址。 | Base URL of the translation API. |
| **OpenAIModel** | string | `gpt-4o-mini` | 模型名（与接口文档一致）。 | Model name (as per API docs). |
| **OpenAIApiKey** | string | `""` | 可选；Bearer 密钥。 | Optional; Bearer API key. |
| **EnableTranslation** | bool | `true` | 是否启用翻译；`false` 时仅投递原文。 | Master switch; when false, only original text is sent. |
| **RequestTimeoutMs** | int | `15000` | 请求超时（毫秒）；当前由引擎默认决定。 | Timeout in ms; currently subject to engine default. |
| **MaxRetryCount** | int | `1` | 可重试错误的最大重试次数。 | Max retries for transient errors. |
| **HeartbeatIntervalMs** | int | `10000` | 心跳间隔（毫秒），0=关闭。 | Heartbeat interval in ms; 0=disabled. |
| **EnableChannelGlobal** | bool | `true` | 是否对全局频道翻译。 | Translate global channel. |
| **EnableChannelGroup** | bool | `true` | 是否对小组频道翻译。 | Translate group channel. |
| **EnableChannelFaction** | bool | `true` | 是否对阵营频道翻译。 | Translate faction channel. |
| **EnableChannelVehicle** | bool | `true` | 是否对载具频道翻译。 | Translate vehicle channel. |
| **EnableChannelLocal** | bool | `true` | 是否对本地频道翻译。 | Translate local channel. |
| **EnableChannelDirect** | bool | `true` | 是否对私聊翻译。 | Translate direct messages. |
| **CircuitBreakerFailureThreshold** | int | `5` | 连续失败多少次后打开熔断器。 | Failures before opening circuit breaker. |
| **CircuitBreakerOpenRequestCount** | int | `20` | 熔断期间快速拒绝的请求次数。 | Requests to reject while breaker is open. |
| **MaxSourceLength** | int | `500` | 单条消息发给 API 的最大字符数。 | Max characters per message sent to API. |
| **RTTAdminPlayerIds** | string | `""` | 逗号分隔的玩家 ID，允许执行 #rtt 命令。 | Comma-separated player IDs for #rtt admin commands. |
| **RTTAdminUids** | string | `""` | 逗号分隔的玩家 UID，同上。 | Comma-separated UIDs; same purpose. |

更多选项见 / More options: [IMPLEMENTATION_STATUS.md](IMPLEMENTATION_STATUS.md#runtime-config-switches-rtctjson).

---

## 游戏内使用 / In-game usage

### 玩家侧 / For players

**中文**

- 玩家**无需手动设置**：客户端会将自己的 UI 语言上报给服务端，服务端按该语言翻译并下发。
- 每条消息玩家会先看到**原文**（游戏原生广播），再看到一条带 `[T]` 前缀的**译文**（RTT 下发）。
- 管理员发送者会额外收到一条「原文 | 中文 | EN | RU」的汇总行（仅自己可见）。
- **非英文输入说明**：游戏内聊天输入框由引擎控制，当前**无法在本模组中切换为中文等输入法**。可先用系统剪贴板粘贴中文等文字到聊天框再发送；或搭配工坊模组（如 [UTF-8 chat on](https://reforger.armaplatform.com/workshop/5EDF4DB9362BF543)）以改善部分非拉丁字符输入。若需游戏内直接使用输入法，需引擎或 UI 层支持，可向官方反馈。

**English**

- **No setup required**: The client reports its UI language to the server; the server translates and sends accordingly.
- Each message appears first as the **original** (game broadcast), then as a **translation** with a `[T]` prefix (from RTT).
- If the sender is an admin, they also get one line with original + Chinese + EN + RU (visible only to them).
- **Non‑English input**: The in-game chat input is controlled by the engine; this mod **cannot enable IME or switch to Chinese/other input methods**. You can paste text from the system clipboard into the chat box, or use a workshop mod such as [UTF-8 chat on](https://reforger.armaplatform.com/workshop/5EDF4DB9362BF543) to improve typing of some non-Latin characters. Full IME support would require engine or UI changes; consider requesting it from the game developers.

### 管理员命令 / Admin commands (#rtt)

**中文**  
以下命令需在**服务端**或**具备管理员权限**的玩家处使用（聊天框输入），权限由 `RTTAdminPlayerIds` / `RTTAdminUids` 或游戏内管理员列表决定。

**English**  
These commands are for the server or players with admin rights (typed in chat). Permission is determined by `RTTAdminPlayerIds` / `RTTAdminUids` or the game’s admin list.

| 命令 / Command | 说明 (中) | Description (EN) |
|----------------|-----------|------------------|
| `#rtt` | 列出所有子命令。 | List all subcommands. |
| `#rtt status` | 翻译开关、模型、缓存、频道开关。 | Translation on/off, model, cache, channel toggles. |
| `#rtt translation on` / `off` | 运行时开启或关闭翻译，立即生效。 | Turn translation on/off at runtime. |
| `#rtt stats` | RPC 发送/成功/丢弃统计及原因。 | RPC sent/delivered/dropped and drop reasons. |
| `#rtt lang <代码>` | 将当前玩家目标语言设为指定代码。 | Set your target language (e.g. zh_cn, en_us). |
| `#rtt channel global/group/faction/vehicle/local/direct on/off` | 开关指定频道的翻译（与游戏频道一致）。 | Enable/disable translation per channel. |
| `#rtt cache clear/clearall/reload` | 清空或重载缓存。 | Clear or reload cache. |
| `#rtt reload` | 从磁盘重新加载 RTCT.JSON。 | Reload RTCT.JSON from disk. |

---

## 运行环境与依赖 / Requirements

**中文**

- **Arma Reforger**（Enfusion 引擎），支持 Listen Server 与 Dedicated Server。
- **可访问的 OpenAI 兼容 HTTP 接口**：自建（如 Ollama）、或云端（如 OpenAI、DeepSeek），需支持 Chat Completions 风格请求。

**English**

- **Arma Reforger** (Enfusion); works in Listen Server and Dedicated Server.
- **An OpenAI-compatible HTTP API** that supports Chat Completions (e.g. Ollama, OpenAI, DeepSeek).

---

## 文档索引 / Documentation

| 文档 / Doc | 内容 (中) | Content (EN) |
|------------|-----------|--------------|
| [IMPLEMENTATION_STATUS.md](IMPLEMENTATION_STATUS.md) | 模块说明、完整配置、日志、语种与 RPC。 | Modules, full config, logs, languages, RPC. |
| [docs/命令.md](docs/命令.md) | #rtt 命令完整说明与示例。 | Full #rtt command reference and examples. |
| [docs/CHAT_FLOW.md](docs/CHAT_FLOW.md) | 聊天链路、RTT 挂钩点、DS/LS 区别。 | Chat flow, RTT hooks, DS vs LS. |
| [docs/ENGINE_LANGUAGE_CODES.md](docs/ENGINE_LANGUAGE_CODES.md) | 引擎语言标识符与 RTT 使用方式。 | Engine language codes and RTT usage. |

---

## 许可证 / License

**中文**  
本项目采用 [Apache License 2.0](LICENSE) 开源。使用、修改与再分发请遵守该许可证及其中关于署名与声明的条款。

**English**  
This project is open source under the [Apache License 2.0](LICENSE). Use, modification, and redistribution must comply with the license, including attribution and notice requirements.
