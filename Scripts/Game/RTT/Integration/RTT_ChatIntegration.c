class RTT_ChatIntegration
{
	protected ref RTT_Module m_Module;
	protected static ref array<string> s_DedupKeys;
	protected static const int DEDUP_CAPACITY = 128;

	void RTT_ChatIntegration(RTT_Module module)
	{
		m_Module = module;
	}

	// Wire this from the actual chat event callback in Arma Reforger.
	void OnChatMessageReceived(string messageId, string senderId, string senderName, string text, int channel, int nowMs, string targetPlayerId = "")
	{
		RTT_ChatEnvelope envelope = new RTT_ChatEnvelope();
		envelope.MessageId = messageId;
		envelope.SenderId = senderId;
		envelope.SenderName = senderName;
		envelope.OriginalText = text;
		envelope.Channel = channel;
		envelope.TargetPlayerId = targetPlayerId;
		envelope.TimestampMs = nowMs;

		array<ref RTT_ClientDelivery> deliveries;
		m_Module.HandleIncomingChat(envelope, nowMs, deliveries);

		for (int i = 0; i < deliveries.Count(); i++)
		{
			RTT_ClientDelivery delivery = deliveries[i];
			PresentToClient(delivery.RecipientPlayerId, envelope.SenderId, envelope.SenderName, delivery.Result.MessageId, delivery.Result);
		}
	}

	protected void PresentToClient(string playerId, string senderId, string senderName, string messageId, RTT_TranslationResult result)
	{
		bool showOriginal = false;
		string line = RTT_ClientPresentation.BuildDisplayLine(senderName, result, showOriginal);

		if (Replication.IsServer())
		{
			SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (!gameMode)
			{
				Print("[RTT] GameMode unavailable, RPC relay failed: " + line);
				return;
			}

			gameMode.RTT_SendTranslatedChatRpc(playerId, senderId, senderName, messageId, line);
			return;
		}

		string dropReason;
		TryInjectLocalTranslatedMessage(playerId, senderId, senderName, messageId, line, dropReason);
	}

	static bool TryInjectLocalTranslatedMessage(string recipientPlayerId, string senderId, string senderName, string messageId, string line, out string dropReason)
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

		array<ref SCR_ChatMessage> messages = manager.GetMessages();
		if (!messages)
		{
			Print("[RTT] Chat messages array unavailable, fallback log: " + line);
			dropReason = "NO_CHAT_MESSAGES_ARRAY";
			return false;
		}

		SCR_ChatMessageGeneral translatedMessage = new SCR_ChatMessageGeneral(line, null, senderIdInt, senderName);
		messages.Insert(translatedMessage);
		return true;
	}

	static void InjectLocalTranslatedMessage(string recipientPlayerId, string senderId, string senderName, string messageId, string line)
	{
		string reason;
		TryInjectLocalTranslatedMessage(recipientPlayerId, senderId, senderName, messageId, line, reason);
	}
}
