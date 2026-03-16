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

- 若消息为空或被识别为运行时命令（如 `/rtt ...`），则只做命令处理并 return。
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
| **谁触发 RTT** | 只有“拥有 SCR_ChatComponent 且被引擎投递了该条消息”的那一端会触发 OnNewMessage，即**收到这条消息的客户端**。 |
| **Dedicated Server** | 没有 PlayerController/SCR_ChatComponent，**不会**收到 OnNewMessage，因此 **RTT 的翻译逻辑在纯 dedicated 上不会跑**；翻译和 RPC 发送只会在“能收到聊天的那一端”执行（ listen server 的主机客户端）。 |
| **Listen Server** | 主机作为收件人之一会触发 OnNewMessage，且此时 IsServer() 为 true，所以 RTT 在主机上执行 HandleIncomingChat + PresentToClient，通过 RPC 把译文发给其他客户端；主机本机译文通过 TryInjectLocalTranslatedMessage 注入。 |
| **channelId 与 RTT 常量** | 0=global, 1=team, 2=direct（与 RTT_MESSAGE_CHANNEL_* 一致）；私聊在 OnNewPrivateMessage 里统一用 RTT_MESSAGE_CHANNEL_DIRECT，targetPlayerId = receiverId.ToString()。 |
| **显示顺序** | 原版先 `super.OnNewMessage`，所以**原文**会先被 SCR_ChatPanelManager 加入 m_aMessages 并显示；RTT 的译文是之后通过 RPC 或 TryInjectLocalTranslatedMessage 再插入一条，所以界面是：先一条原文，再一条（或多条）译文。 |

---

## 4. 若要支持 Dedicated Server

若希望**仅在服务端**做一次翻译再分发给所有客户端，需要不依赖“服务端上的 OnNewMessage”：

- 在**服务端**找“收到聊天事件”的其它入口（例如 GameMode、Session 或引擎暴露的“服务端聊天事件”），在那边拿到 msg、channelId、senderId、receiverId（私聊时），再调用当前 RTT 的 HandleIncomingChat + PresentToClient（或等价的“按收件人列表 RPC”）；或
- 保留在客户端挂钩，但**只在服务端执行 RTT**：例如由**发送方客户端**在发送后通过 RPC 把 (msg, channelId, senderId, …) 上报给服务端，服务端做翻译并 RPC 给各收件人（需要防止作弊/滥发，并和引擎的聊天复制协调）。

当前实现未做上述两种之一，因此**仅在 Listen Server 下能完整工作**；Dedicated 上 RTT 不会收到聊天，也不会发起翻译或 RPC。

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
