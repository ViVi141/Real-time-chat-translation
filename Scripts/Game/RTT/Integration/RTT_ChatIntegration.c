class RTT_AdminMultiLangReadyImpl : RTT_AdminMultiLangReady
{
	protected ref RTT_ChatIntegration m_Integration;
	protected int m_ChannelId;

	void RTT_AdminMultiLangReadyImpl(RTT_ChatIntegration integration, int channelId)
	{
		m_Integration = integration;
		m_ChannelId = channelId;
	}

	override void OnReady(string recipientId, string senderId, string senderName, string messageId, RTT_TranslationResult result)
	{
		if (m_Integration)
			m_Integration.PresentToClient(recipientId, senderId, senderName, messageId, result, m_ChannelId);
	}
}

class RTT_ChatIntegration
{
	protected ref RTT_Module m_Module;
	protected static ref array<string> s_DedupKeys;
	protected static const int DEDUP_CAPACITY = 128;

	void RTT_ChatIntegration(RTT_Module module)
	{
		m_Module = module;
	}

	protected static string ChannelIdToName(int channel)
	{
		return RTT_ChannelResolver.GetChannelDisplayName(channel);
	}

	// Wired from Arma Reforger chat via modded SCR_ChatComponent (OnNewMessage / OnNewPrivateMessage) in RTT_ChatComponentHook.
	void OnChatMessageReceived(string messageId, string senderId, string senderName, string text, int channel, int nowMs, string targetPlayerId = "")
	{
		string channelName = ChannelIdToName(channel);
		string ts = SCR_DateTimeHelper.GetDateTimeLocal();
		string senderLang = "";
		if (m_Module)
			senderLang = m_Module.GetPlayerLanguage(senderId);
		if (senderLang == "")
			senderLang = "-";
		Print(string.Format("[RTT] uid=%1 state=received [%2] playerId=%3 name=%4 senderLang=%5 text=\"%6\" channel=%7 target=%8",
			messageId, ts, senderId, senderName, senderLang, text, channelName, targetPlayerId));

		RTT_ChatEnvelope envelope = new RTT_ChatEnvelope();
		envelope.MessageId = messageId;
		envelope.SenderId = senderId;
		envelope.SenderName = senderName;
		envelope.OriginalText = text;
		envelope.Channel = channel;
		envelope.TargetPlayerId = targetPlayerId;
		envelope.TimestampMs = nowMs;

		array<ref RTT_ClientDelivery> deliveries;
		RTT_AdminMultiLangReadyImpl readyCallback = new RTT_AdminMultiLangReadyImpl(this, envelope.Channel);
		m_Module.HandleIncomingChat(envelope, nowMs, deliveries, readyCallback);

		// 必须用当前信封的 MessageId，不能用 delivery.Result.MessageId：命中缓存时 Result 来自首次请求，
		// MessageId 仍是旧消息（如 rtt_1_4），会导致后续频道投递在客户端被去重误判为重复而丢弃。
		for (int i = 0; i < deliveries.Count(); i++)
		{
			RTT_ClientDelivery delivery = deliveries[i];
			PresentToClient(delivery.RecipientPlayerId, envelope.SenderId, envelope.SenderName, envelope.MessageId, delivery.Result, envelope.Channel);
		}
	}

	void PresentToClient(string playerId, string senderId, string senderName, string messageId, RTT_TranslationResult result, int channelId)
	{
		bool showOriginal = false;
		string line = RTT_ClientPresentation.BuildDisplayLine(senderName, result, showOriginal);

		string stateStr = "delivered";
		if (result.State == RTT_TRANSLATION_STATE_TRANSLATED)
			stateStr = "delivered";
		else if (result.State == RTT_TRANSLATION_STATE_FAILED)
			stateStr = "delivered_failed";
		else
			stateStr = "delivered_original";
		string logLine = line;
		if (logLine.Length() > 80)
			logLine = logLine.Substring(0, 80) + "...";
		Print(string.Format("[RTT] uid=%1 state=%2 recipient=%3 line=\"%4\"", messageId, stateStr, playerId, logLine));

		if (Replication.IsServer())
		{
			SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (!gameMode)
			{
				Print("[RTT] GameMode unavailable, RPC relay failed: " + line);
				return;
			}

			gameMode.RTT_SendTranslatedChatRpc(playerId, senderId, senderName, messageId, line, channelId);
			return;
		}

		string dropReason;
		TryInjectLocalTranslatedMessage(playerId, senderId, senderName, messageId, line, dropReason, channelId);
	}

	static bool TryInjectLocalTranslatedMessage(string recipientPlayerId, string senderId, string senderName, string messageId, string line, out string dropReason, int channelId)
	{
		dropReason = "";

		int localPlayerId = SCR_PlayerController.GetLocalPlayerId();
		if (localPlayerId <= 0)
		{
			dropReason = "NO_LOCAL_PLAYER";
			return false;
		}

		if (recipientPlayerId != localPlayerId.ToString())
		{
			dropReason = "NOT_RECIPIENT";
			return false;
		}

		if (!s_DedupKeys)
			s_DedupKeys = new array<string>();

		string dedupKey = recipientPlayerId + "|" + messageId;
		if (s_DedupKeys.Find(dedupKey) >= 0)
		{
			dropReason = "DUPLICATE";
			return false;
		}

		s_DedupKeys.Insert(dedupKey);
		if (s_DedupKeys.Count() > DEDUP_CAPACITY)
			s_DedupKeys.RemoveOrdered(0);

		int senderIdInt = senderId.ToInt();

		SCR_ChatPanelManager manager = SCR_ChatPanelManager.GetInstance();
		if (!manager)
		{
			Print("[RTT] ChatPanelManager not available, fallback log: " + line);
			dropReason = "NO_CHAT_PANEL_MANAGER";
			return false;
		}

		manager.OnNewMessageGeneral(line, channelId, senderIdInt);
		return true;
	}

	static void InjectLocalTranslatedMessage(string recipientPlayerId, string senderId, string senderName, string messageId, string line, int channelId)
	{
		string reason;
		TryInjectLocalTranslatedMessage(recipientPlayerId, senderId, senderName, messageId, line, reason, channelId);
	}
}
