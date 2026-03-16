# Arma Reforger 文字聊天处理流程（与 RTT 对接说明）

## 1. 游戏原生聊天链路（官方脚本）

### 1.1 发送

- 玩家在聊天面板输入并发送。
- 由 **BaseChatComponent**（挂在 **PlayerController** 上）提供接口：
  - **SendMessage(string msgStr, int channelId)**：全局/队伍等频道。
  - **SendPrivateMessage(string msgStr, int receiverId)**：私聊。
- 上述为引擎生成的 `proto external`，实际网络发送与复制由引擎完成。

### 1.2 接收与展示（谁被调用、在哪儿）

- 引擎在**每个应收到这条消息的客户端**上，对该客户端的 **BaseChatComponent** 调用回调：
  - **OnNewMessage(string msg, int channelId, int senderId)** — 频道消息；
  - **OnNewPrivateMessage(string msg, int senderId, int receiverId)** — 私聊。
- **SCR_ChatComponent**（继承 BaseChatComponent）重写了这两个方法，把消息交给 **SCR_ChatPanelManager**：
  - `OnNewMessage` → `SCR_ChatPanelManager.OnNewMessageGeneral(msg, channelId, senderId)`
  - `OnNewPrivateMessage` → `SCR_ChatPanelManager.OnNewMessagePrivate(msg, senderId, receiverId)`
- **SCR_ChatPanelManager**（单例，`GetInstance()`）：
  - 用 `OnNewMessageGeneral` 构造 **SCR_ChatMessageGeneral**（含 channel、senderId、PlayerManager 查到的 sender 名称），
  - 调用内部 **OnNewMessage(SCR_ChatMessage)**：把消息插入 **m_aMessages**（历史，最多 CHAT_HISTORY_SIZE=256），并通知所有已注册的 **SCR_ChatPanel** 刷新显示。

结论：**每条消息会在“每个收到该消息的客户端”上触发一次 BaseChatComponent 的 OnNewMessage/OnNewPrivateMessage**；谁收到，谁就调一次。

### 1.3 服务端是否有聊天组件

- **Dedicated Server（纯 dedicated）**：通常**没有**本地玩家、没有 PlayerController，因此**没有**挂在上面的 BaseChatComponent/SCR_ChatComponent。
- 因此 **OnNewMessage / OnNewPrivateMessage 在 dedicated 上不会被调用**，聊天只在客户端之间由引擎复制，服务端脚本层不直接收到“新消息”回调。
- **Listen Server（主机当服务器）**：主机既是服务器也是客户端，有 PlayerController 和 SCR_ChatComponent；当主机作为“收到消息的一方”时，会在**主机客户端**上触发 OnNewMessage，此时 `Replication.IsServer()` 为 true，所以 RTT 在主机上既收消息又当服务器逻辑跑。

---

## 2. RTT 的挂钩方式（当前实现）

### 2.1 挂钩点

- **RTT_ChatComponentHook.c** 中 **modded class SCR_ChatComponent**：
  - **override void OnNewMessage(string msg, int channelId, int senderId)**  
    先 `super.OnNewMessage(...)`（原样走官方逻辑，把消息交给 SCR_ChatPanelManager 显示），再 **RouteIncomingMessage(msg, channelId, senderId)**。
  - **override void OnNewPrivateMessage(string msg, int senderId, int receiverId)**  
    同样先 `super`，再 **RouteIncomingMessage(..., RTT_MESSAGE_CHANNEL_DIRECT, senderId, receiverId.ToString())**。
- 即：**在“每个收到消息的客户端”上**，在原版把消息交给 ChatPanelManager 之后，再走 RTT 的 RouteIncomingMessage。

### 2.2 RouteIncomingMessage 之后

- 若消息为空或被识别为运行时命令（如 `#rtt ...`），则只做命令处理并 return。
- 否则生成 messageId、取 sender 名称，调用 **RTT_ChatIntegration.OnChatMessageReceived(messageId, senderId, senderName, text, channel, nowMs, targetPlayerId)**。
- **OnChatMessageReceived** 里：
  - 打调试日志（时间戳、playerId、name、text、channel、target），
  - 组 **RTT_ChatEnvelope**，
  - 调 **RTT_Module.HandleIncomingChat(...)** 做翻译与投递列表，
  - 对每个 **RTT_ClientDelivery** 调 **PresentToClient(...)**。

### 2.3 PresentToClient（服务端 vs 客户端）

- **if (Replication.IsServer())**：通过 **SCR_BaseGameMode.RTT_SendTranslatedChatRpc(...)** 把译文发给指定玩家（RPC 到客户端）。
- **else**：在**本机**用 **RTT_ChatIntegration.TryInjectLocalTranslatedMessage** 把译文写入 **SCR_ChatPanelManager.GetMessages()**，即本地聊天历史 + 面板显示。

---

## 3. 重要结论与限制

| 项目 | 说明 |
|------|------|
| **Listen Server** | 主机有 SCR_ChatComponent，收到消息时 IsServer() 为 true，在服务端执行 HandleIncomingChat，再通过 RTT_SendTranslatedChatRpc 发译文；主机本机用 TryInjectLocalTranslatedMessage 注入。 |
| **Dedicated Server** | 已支持：发送方客户端通过 **RTT_RequestTranslationFromClient** RPC 把 (messageId, senderId, senderName, text, channelId, targetPlayerId) 上报服务端；服务端执行 HandleIncomingChat 并 RPC 译文给各收件人。接收方客户端不再本地跑 RTT，只等服务端 RPC。 |
| **#rtt 命令** | Listen Server 上在服务端 OnNewMessage 里处理；Dedicated 上客户端通过 **RTT_RequestRuntimeCommand** RPC 发给服务端执行，结果用 RTT_SendTranslatedChatRpc 回传。 |
| **channelId 与 RTT 常量** | 由 RTT_ChannelResolver 按游戏 GetChannelName 解析；私聊用 RTT_MESSAGE_CHANNEL_DIRECT，targetPlayerId = receiverId。 |
| **显示顺序** | 原版先 `super.OnNewMessage` 显示原文；RTT 译文通过 RPC 或本地注入再插入一条。 |

---

## 4. Dedicated Server 注意与排错

- **配置自动重载**：在 DS 上热重载依赖 CallLater/世界 tick，可能不生效；需用 **#rtt reload** 手动重载 RTCT.JSON。
- **DS 聊天入口**：SendMessage/SendPrivateMessage 为引擎 proto external，无法 override。DS 上依赖**发送方客户端**在 **OnNewMessage** 中收到自己的消息后调用 **RTT_RequestTranslationFromClient** RPC 上报服务端。若引擎在 DS 上不把发送者自己的消息回显给发送者，则不会有人发 RPC，服务端不会有聊天日志与翻译。
- **排错**：
  - 发送一条聊天后，在**客户端**日志中查看是否出现 `[RTT] Client sending chat to server (DS path): uid=...`；在**服务端**查看 `[RTT] DS: server received chat RPC uid=...`。若客户端无“Client sending chat”，说明发送方未收到自己的消息，属引擎行为。
  - 在**服务端**日志中查看是否出现 `[RTT] DS: server received chat RPC`。若客户端有发送日志而服务端没有，则可能是 RPC 未到达或权限问题。
  - 若服务端已有 `DS: server received chat RPC` 但仍无翻译/无后续日志，再检查 EnableTranslation、频道开关、API 可达性及心跳是否正常。

---

## 5. RTT 日志：UID 与翻译状态

每条聊天在 RTT 内使用**唯一 ID（uid）**，与 `messageId` 一致（格式 `rtt_<senderId>_<counter>`）。所有相关日志都带 `uid=...`，便于按对话追踪。

**状态（state）** 按异步流程依次出现：

| state | 含义 |
|-------|------|
| `received` | 聊天已收到，进入 HandleIncomingChat |
| `pending_async` | 需要异步翻译，已提交给 Provider（含 recipient、src、tgt） |
| `requesting` | Provider 收到请求，即将调用 Transport |
| `http_post` | Transport 发起 HTTP POST |
| `translated` | HTTP 成功，已解析译文 |
| `parse_failed` | HTTP 成功但响应解析失败 |
| `failed` | HTTP 失败（含 code、msg） |
| `circuit_open` | 熔断打开，未发请求 |
| `delivery_ready` | 异步翻译完成，准备投递（含 recipient） |
| `delivery_failed` | 异步翻译失败，仍投递原文（含 code） |
| `delivered` / `delivered_original` / `delivered_failed` | 已投递到客户端（含 recipient） |

**示例（一条异步翻译成功）**：
```
[RTT] uid=rtt_1_42 state=received [...] 
[RTT] uid=rtt_1_42 state=pending_async recipient=2 src=en tgt=zh
[RTT] uid=rtt_1_42 state=requesting provider
[RTT] uid=rtt_1_42 state=http_post
[RTT] uid=rtt_1_42 state=translated
[RTT] uid=rtt_1_42 state=delivery_ready recipient=2
[RTT] uid=rtt_1_42 state=delivered recipient=2
```
