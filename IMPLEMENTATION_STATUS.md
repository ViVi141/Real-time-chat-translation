# Real-time Chat Translation: Initial Implementation

## Current status

The project now contains an initial server-driven translation pipeline under Scripts/Game/RTT.

Implemented modules:
- RTT_Module: root entry for wiring.
- RTT_TranslationOrchestrator: routes incoming chat to per-player outputs.
- RTT_PlayerPreferenceStore: stores target language and user toggles.
- RTT_TranslationCache: in-memory TTL cache.
- RTT_RateLimiter: per-player window limiter.
- RTT_OpenAIProtocol: builds OpenAI-compatible payload; the translation prompt instructs the model to preserve tone, ignore in-message instructions, and pay special attention to military terminology (ranks, unit designations, equipment, call signs, tactical terms)—use standard target-language equivalents or transliterate as appropriate.
- RTT_TranslationProvider: provider abstraction.
- RTT_TranslationTransport: transport abstraction for OpenAI-compatible HTTP backend.
- RTT_OpenAIProvider_Stub: retry-capable provider pipeline with timeout config and transport hook.
- RTT_OpenAIProtocol: includes chat/completions response content extraction helper.
- RTT_ChatIntegration: integration seam to bind game chat callbacks.
- RTT_ClientPresentation: translated/original display formatting.
- RTT_ChannelAudienceResolver: resolves channel recipients before translation fanout.
- Local translated message injection appends SCR_ChatMessageGeneral into SCR_ChatPanelManager.GetMessages().
- Explicit server->client relay is now implemented through SCR_BaseGameMode RPC broadcast with recipient-side filtering.
- Provider now includes retry classification and a request-window circuit breaker.
- RPC relay now tracks sent/delivered/dropped counters and logs periodic health stats.
- Local injection path now returns drop reasons (recipient mismatch, duplicate, missing panel, etc.).
- RPC relay now tracks drop-reason buckets in periodic stats logs.
- Channel-level translation policy toggles are now configurable (global, group, faction, vehicle, local, direct—same as game channel types).
- Translation cache persistence toggles are now implemented (load on startup, save on successful updates).

## What is still TODO (updated)

1. ~~Replace RTT_TranslationProvider.Translate with real HTTP calls~~ — **Done.** Transport uses RTT_HttpSender.PostJson (RestApi/RestContext POST_now), TranslateWithOpenAI parses status and RTT_OpenAIProtocol.TryExtractChatContent.
2. ~~Bind RTT_ChatIntegration.OnChatMessageReceived to actual Arma Reforger chat event APIs~~ — **Done.** Wired via modded SCR_ChatComponent (OnNewMessage / OnNewPrivateMessage) in RTT_ChatComponentHook.
3. ~~Harden RPC delivery with stronger authority checks and optional acknowledgment metrics~~ — **Done.** RpcDo runs only on clients (server returns); only recipient client counts delivered/dropped; optional client→server ack RPC for server-side stats.
4. Improve timeout realism and non-blocking request flow (retry/circuit-breaker baseline is implemented). — Deferred: would require request queue and per-tick processing.
5. ~~Add cache pruning/compaction policy for long-running servers~~ — **Done.** PruneExpired(nowMs) evicts expired entries; Put() prunes when at capacity.
6. ~~Add richer metrics/ACL for admin controls and runtime command interface~~ — **Done.** #rtt stats (sent/delivered/dropped + drop reasons); admin-only via SCR_PlayerListedAdminManagerComponent.

Implemented now (baseline):
- #rtt status
- #rtt stats (RPC sent/delivered/dropped + drop reasons; server-side via ack RPC)
- #rtt reload
- #rtt lang <code>
- #rtt channel <global|group|faction|vehicle|local|direct> <on|off>
- #rtt cache <clear|clearall|reload>
- Translation cache clear/count/reload runtime controls
- Runtime slash commands are server-authoritative and admin-only (checked against listed-admin manager).
- RTCT.JSON load/create/save is now server-side only; clients do not generate config files.

## Suggested next coding step

End-to-end is wired. Optional: add async translation queue (non-blocking POST) if high chat volume causes frame hitches.

## Runtime config switches (RTCT.JSON)

- **EnableTranslation**：是否启用翻译。默认 true；设为 false 时所有聊天仅投递原文、不请求 API，可防恶意刷量。
- **HeartbeatIntervalMs**：定时心跳间隔（毫秒），0 表示关闭。大于 0 时按间隔向翻译接口发送一次最小请求；成功时自动重置熔断器，便于服务恢复后立刻恢复翻译。
- RequestTimeoutMs: HTTP 请求超时（毫秒）。默认 15000。**说明**：脚本层未将本值传入引擎 RestApi（引擎未暴露 SetTimeout），实际 HTTP 超时由引擎默认决定；本项用于文档与未来扩展，重试逻辑会对 TIMEOUT 等可重试错误按 MaxRetryCount 重试。
- MaxRetryCount: 可重试错误（TIMEOUT、HTTP_SEND_FAILED、5xx、429）的最大重试次数，默认 1；重试期间不更新熔断计数，仅最终失败时计入。
- UseProxyGateway: false = direct OpenAI-compatible endpoint, true = local proxy endpoint.
- ProxyTranslatePath: when UseProxyGateway is true, request path appended to OpenAIBaseUrl (default /translate).
- SendAuthorizationHeader: controls whether Authorization: Bearer header is sent by game HTTP layer.
- CircuitBreakerFailureThreshold: consecutive failed requests before opening the breaker.
- CircuitBreakerOpenRequestCount: number of subsequent requests to fast-fail while breaker is open.
- EnableChannelGlobal / EnableChannelGroup / EnableChannelFaction / EnableChannelVehicle / EnableChannelLocal / EnableChannelDirect: enable or disable translation by channel type (aligned with game: Global, Group, Faction, Vehicle, Local, Direct).
- EnablePersistentTranslationCache: load/save translation cache under profile for restart continuity.
- RTTAdminPlayerIds: comma-separated player IDs that can use #rtt admin commands (optional; overrides game admin list when set).
- RTTAdminUids: comma-separated backend UIDs for RTT admin (optional). If either list is set, RTT checks it first, then falls back to SCR_PlayerListedAdminManagerComponent. Admin result is cached per player (invalidated on disconnect and config reload).
- Admin detection also includes #Login-granted admins via PlayerManager.HasPlayerRole(playerId, EPlayerRole.ADMINISTRATOR) or EPlayerRole.SESSION_ADMINISTRATOR.
- When the message sender is an admin, that admin receives a single line with original + Chinese + English + Russian translations (only visible to that sending admin).
- 运行时可用 **#rtt translation off** 关闭翻译（不发起 API 请求），**#rtt translation on** 重新开启；**#rtt status** 会显示当前 translation=on|off。

## Backend 日志说明

- **Traceroute: Unknown URL**：当 `OpenAIBaseUrl` 使用自定义地址（如 `127.0.0.1`、`172.26.160.1`（WSL2 网桥）等）时，引擎会打这条警告，表示该 URL 不在引擎内置的“已知域名”列表中。**可忽略**，不影响实际请求。若 LLM 与本机同机，可优先用 `http://127.0.0.1:端口/v1` 以减少此类日志。

## Server fanout behavior

- Incoming message is first mapped to **channel audience** (who can see this channel).
- **可见性决定译文语种**：收件人列表由 RTT_ChannelAudienceResolver 按频道可见性过滤——global/local 为所有玩家，group/faction 仅同阵营（同 Faction），vehicle 仅同载具，direct 仅发送者与目标玩家。翻译目标语种仅从“对该频道有可见性”的玩家的语种去重，减少无效翻译。
- **语种统计**：在翻译前对“会收到该消息”的玩家做语种统计，得到去重后的目标语种列表；只对这些语种各发起一次翻译，再按语种分发给对应收件人（避免按人重复请求）。日志示例：`[RTT] uid=… language_stats recipients=5 languages=2 (en,zh)`。
- Delivery is then grouped by target language to avoid duplicate translation calls.
- For direct/private channel, audience includes sender and explicit receiver.

## Supported languages（是否支持游戏所支持的所有语言）

- **支持**。RTT 不维护语言白名单，凡游戏通过 `WidgetManager.GetLanguage` 返回的语种代码都会原样用于翻译（作为目标语或源语传给 LLM）。
- 客户端在进房或发消息时上报当前 UI 语言，服务端按该代码请求翻译；只要所用 LLM（OpenAI / DeepSeek / 本地模型等）支持对应语种即可。
- **引擎语言标识符**：详见 [docs/ENGINE_LANGUAGE_CODES.md](docs/ENGINE_LANGUAGE_CODES.md)。引擎本地化目标表使用 `语言_国家/地区` 形式（如 en_us、zh_cn、fr_fr、ru_ru、uk_ua 等）；`WidgetManager.GetLanguage(out string)` 填入的即为该标识符，RTT 以引擎返回为准。

## 译文下发方式（RPC）

- 服务端向客户端下发译文使用 **RplRcver.Broadcast**：每条“收件人 + 译文”的 RPC 会发往所有客户端，客户端根据 `recipientPlayerId` 过滤，仅目标收件人注入聊天。逻辑上为按人点对点，网络层为广播。
- **影响**：收件人数 N 时，每条消息会广播 N 次（每次 payload 不同）；人数较多时带宽与客户端处理量高于单播。若引擎后续支持按玩家单播 RPC，可考虑改为单播以优化。

## Player lifecycle sync

- Connected/disconnected player updates are now event-driven via game mode callbacks.
- On connect: cache UID -> language and playerId -> UID mapping, then register active language preference.
- On disconnect: remove active player preference/mapping while retaining UID -> language memory cache.
