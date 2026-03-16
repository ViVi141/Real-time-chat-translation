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

## What is still TODO

1. Replace RTT_TranslationProvider.Translate with real HTTP calls to your OpenAI-compatible endpoint.
1.1 Replace RTT_TranslationTransport.TranslateWithOpenAI with real HTTP POST and response parse.
1.2 Implement RTT_HttpSender.PostJson using the actual Enfusion HTTP API in your target game build. (Done with RestApi/RestContext/POST_now baseline)
2. Bind RTT_ChatIntegration.OnChatMessageReceived to actual Arma Reforger chat event APIs.
3. Harden RPC delivery with stronger authority checks and optional acknowledgment metrics.
4. Improve timeout realism and non-blocking request flow (retry/circuit-breaker baseline is implemented).
5. Add cache pruning/compaction policy for long-running servers (baseline persistence is implemented).
6. Add richer metrics/ACL for admin controls and runtime command interface (baseline /rtt commands are implemented).

Implemented now (baseline):
- /rtt status
- /rtt reload
- /rtt lang <code>
- /rtt channel <global|team|direct> <on|off>
- /rtt cache <clear|clearall|reload>
- Translation cache clear/count/reload runtime controls
- Runtime slash commands are server-authoritative and admin-only (checked against listed-admin manager).
- RTCT.JSON load/create/save is now server-side only; clients do not generate config files.

## Suggested next coding step

Implement provider networking first, then connect one real chat callback and one client display callback for end-to-end verification.

## Runtime config switches (RTCT.JSON)

- UseProxyGateway: false = direct OpenAI-compatible endpoint, true = local proxy endpoint.
- ProxyTranslatePath: when UseProxyGateway is true, request path appended to OpenAIBaseUrl (default /translate).
- SendAuthorizationHeader: controls whether Authorization: Bearer header is sent by game HTTP layer.
- CircuitBreakerFailureThreshold: consecutive failed requests before opening the breaker.
- CircuitBreakerOpenRequestCount: number of subsequent requests to fast-fail while breaker is open.
- EnableChannelGlobal / EnableChannelTeam / EnableChannelDirect: enable or disable translation by channel type.
- EnablePersistentTranslationCache: load/save translation cache under profile for restart continuity.

## Server fanout behavior

- Incoming message is first mapped to channel audience.
- Delivery is then grouped by target language to avoid duplicate translation calls.
- For direct/private channel, audience includes sender and explicit receiver.

## Player lifecycle sync

- Connected/disconnected player updates are now event-driven via game mode callbacks.
- On connect: cache UID -> language and playerId -> UID mapping, then register active language preference.
- On disconnect: remove active player preference/mapping while retaining UID -> language memory cache.
