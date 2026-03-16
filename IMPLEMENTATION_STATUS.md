# Real-time Chat Translation: Initial Implementation

## Current status

The project now contains an initial server-driven translation pipeline under Scripts/Game/RTT.

Implemented modules:
- RTT_Module: root entry for wiring.
- RTT_TranslationOrchestrator: routes incoming chat to per-player outputs.
- RTT_PlayerPreferenceStore: stores target language and user toggles.
- RTT_TranslationCache: in-memory TTL cache.
- RTT_RateLimiter: per-player window limiter.
- RTT_OpenAIProtocol: builds OpenAI-compatible payload.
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
- Channel-level translation policy toggles are now configurable (global/team/direct).
- Translation cache persistence toggles are now implemented (load on startup, save on successful updates).

## What is still TODO (updated)

1. ~~Replace RTT_TranslationProvider.Translate with real HTTP calls~~ — **Done.** Transport uses RTT_HttpSender.PostJson (RestApi/RestContext POST_now), TranslateWithOpenAI parses status and RTT_OpenAIProtocol.TryExtractChatContent.
2. ~~Bind RTT_ChatIntegration.OnChatMessageReceived to actual Arma Reforger chat event APIs~~ — **Done.** Wired via modded SCR_ChatComponent (OnNewMessage / OnNewPrivateMessage) in RTT_ChatComponentHook.
3. ~~Harden RPC delivery with stronger authority checks and optional acknowledgment metrics~~ — **Done.** RpcDo runs only on clients (server returns); only recipient client counts delivered/dropped; optional client→server ack RPC for server-side stats.
4. Improve timeout realism and non-blocking request flow (retry/circuit-breaker baseline is implemented). — Deferred: would require request queue and per-tick processing.
5. ~~Add cache pruning/compaction policy for long-running servers~~ — **Done.** PruneExpired(nowMs) evicts expired entries; Put() prunes when at capacity.
6. ~~Add richer metrics/ACL for admin controls and runtime command interface~~ — **Done.** /rtt stats (sent/delivered/dropped + drop reasons); admin-only via SCR_PlayerListedAdminManagerComponent.

Implemented now (baseline):
- /rtt status
- /rtt stats (RPC sent/delivered/dropped + drop reasons; server-side via ack RPC)
- /rtt reload
- /rtt lang <code>
- /rtt channel <global|team|direct> <on|off>
- /rtt cache <clear|clearall|reload>
- Translation cache clear/count/reload runtime controls
- Runtime slash commands are server-authoritative and admin-only (checked against listed-admin manager).
- RTCT.JSON load/create/save is now server-side only; clients do not generate config files.

## Suggested next coding step

End-to-end is wired. Optional: add async translation queue (non-blocking POST) if high chat volume causes frame hitches.

## Runtime config switches (RTCT.JSON)

- UseProxyGateway: false = direct OpenAI-compatible endpoint, true = local proxy endpoint.
- ProxyTranslatePath: when UseProxyGateway is true, request path appended to OpenAIBaseUrl (default /translate).
- SendAuthorizationHeader: controls whether Authorization: Bearer header is sent by game HTTP layer.
- CircuitBreakerFailureThreshold: consecutive failed requests before opening the breaker.
- CircuitBreakerOpenRequestCount: number of subsequent requests to fast-fail while breaker is open.
- EnableChannelGlobal / EnableChannelTeam / EnableChannelDirect: enable or disable translation by channel type.
- EnablePersistentTranslationCache: load/save translation cache under profile for restart continuity.
- RTTAdminPlayerIds: comma-separated player IDs that can use /rtt admin commands (optional; overrides game admin list when set).
- RTTAdminUids: comma-separated backend UIDs for RTT admin (optional). If either list is set, RTT checks it first, then falls back to SCR_PlayerListedAdminManagerComponent. Admin result is cached per player (invalidated on disconnect and config reload).
- Admin detection also includes #Login-granted admins via PlayerManager.HasPlayerRole(playerId, EPlayerRole.ADMINISTRATOR) or EPlayerRole.SESSION_ADMINISTRATOR.
- When the message sender is an admin, that admin receives a single line with original + Chinese + English + Russian translations (only visible to that sending admin).

## Server fanout behavior

- Incoming message is first mapped to channel audience.
- Delivery is then grouped by target language to avoid duplicate translation calls.
- For direct/private channel, audience includes sender and explicit receiver.

## Player lifecycle sync

- Connected/disconnected player updates are now event-driven via game mode callbacks.
- On connect: cache UID -> language and playerId -> UID mapping, then register active language preference.
- On disconnect: remove active player preference/mapping while retaining UID -> language memory cache.
