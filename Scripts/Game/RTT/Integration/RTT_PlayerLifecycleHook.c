modded class SCR_BaseGameMode
{
	protected static int s_RttRpcSent;
	protected static int s_RttRpcDelivered;
	protected static int s_RttRpcDropped;
	protected static ref array<string> s_RttDropReasonKeys;
	protected static ref array<int> s_RttDropReasonCounts;
	protected static int s_RTT_ServerMessageCounter;

	//! Public entry for client: sends RPC to server (Rpc is protected).
	void SendRTT_ReportClientLanguage(string playerId, string languageCode)
	{
		Rpc(RTT_ReportClientLanguage, playerId, languageCode);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RTT_ReportClientLanguage(string playerId, string languageCode)
	{
		if (!Replication.IsServer())
			return;

		if (playerId == "" || languageCode == "")
			return;

		RTT_Module module = RTT_Module.GetInstance();
		if (!module)
			return;

		module.UpsertPlayerLanguage(playerId, languageCode, true, false);
		Print(string.Format("[RTT] Client language reported: playerId=%1 lang=%2", playerId, languageCode));
	}

	//! Called from SCR_ChatComponent RPC handler on server (DS path). senderLang from client so DS uses correct language (no race with ReportClientLanguage).
	void RTT_ProcessChatFromClient(string messageId, string senderId, string senderName, string senderLang, string text, int channelId, string targetPlayerId)
	{
		if (!Replication.IsServer())
			return;

		Print(string.Format("[RTT] DS: server received chat RPC uid=%1 sender=%2 lang=%3 channel=%4 len=%5", messageId, senderId, senderLang, channelId.ToString(), text.Length().ToString()));

		RTT_Module module = RTT_Module.GetInstance();
		if (!module)
			return;

		if (senderLang != "")
			module.UpsertPlayerLanguage(senderId, senderLang, true, false);

		s_RTT_ServerMessageCounter = s_RTT_ServerMessageCounter + 1;
		int nowMs = s_RTT_ServerMessageCounter;

		RTT_ChatIntegration integration = new RTT_ChatIntegration(module);
		integration.OnChatMessageReceived(messageId, senderId, senderName, text, channelId, nowMs, targetPlayerId);
	}

	//! Public entry for client: sends RPC to server (Rpc is protected).
	void SendRTT_RequestRuntimeCommand(string issuerPlayerId, string rawMessage)
	{
		Rpc(RTT_RequestRuntimeCommand, issuerPlayerId, rawMessage);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RTT_RequestRuntimeCommand(string issuerPlayerId, string rawMessage)
	{
		if (!Replication.IsServer())
			return;

		RTT_Module module = RTT_Module.GetInstance();
		if (!module)
			return;

		if (!module.IsPlayerAdmin(issuerPlayerId))
		{
			RTT_SendTranslatedChatRpc(issuerPlayerId, "0", "RTT", "rtt_cmd_denied", "(RTT) Permission denied. Admin required.", RTT_MESSAGE_CHANNEL_GLOBAL);
			return;
		}

		string response;
		if (!module.HandleRuntimeCommand(issuerPlayerId, rawMessage, response))
			return;

		s_RTT_ServerMessageCounter = s_RTT_ServerMessageCounter + 1;
		RTT_SendTranslatedChatRpc(issuerPlayerId, "0", "RTT", "rtt_cmd_srv_" + s_RTT_ServerMessageCounter.ToString(), response, RTT_MESSAGE_CHANNEL_GLOBAL);
	}

	void RTT_SendTranslatedChatRpc(string recipientPlayerId, string senderId, string senderName, string messageId, string line, int channelId)
	{
		if (!Replication.IsServer())
			return;

		if (recipientPlayerId == "" || line == "")
		{
			s_RttRpcDropped = s_RttRpcDropped + 1;
			TrackDropReason("INVALID_PAYLOAD");
			return;
		}

		s_RttRpcSent = s_RttRpcSent + 1;

		Rpc(RpcDo_RTT_DeliverTranslatedChat, recipientPlayerId, senderId, senderName, messageId, line, channelId);

		int localId = SCR_PlayerController.GetLocalPlayerId();
		if (localId > 0 && recipientPlayerId == localId.ToString())
		{
			string dropReason;
			bool delivered = RTT_ChatIntegration.TryInjectLocalTranslatedMessage(recipientPlayerId, senderId, senderName, messageId, line, dropReason, channelId);
			if (delivered)
			{
				s_RttRpcDelivered = s_RttRpcDelivered + 1;
				Print(string.Format("[RTT] uid=%1 inject=ok (local/server) recipient=%2", messageId, recipientPlayerId));
			}
			else
			{
				s_RttRpcDropped = s_RttRpcDropped + 1;
				TrackDropReason(dropReason);
				Print(string.Format("[RTT] uid=%1 inject=fail (local/server) reason=%2 recipient=%3", messageId, dropReason, recipientPlayerId));
			}
		}

		MaybePrintRttRpcStats();
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_RTT_DeliverTranslatedChat(string recipientPlayerId, string senderId, string senderName, string messageId, string line, int channelId)
	{
		if (Replication.IsServer())
			return;

		int localId = SCR_PlayerController.GetLocalPlayerId();
		Print(string.Format("[RTT] uid=%1 RPC_received recipient=%2 localId=%3", messageId, recipientPlayerId, localId));

		if (localId <= 0)
			return;

		if (recipientPlayerId != localId.ToString())
			return;

		string dropReason;
		bool delivered = RTT_ChatIntegration.TryInjectLocalTranslatedMessage(recipientPlayerId, senderId, senderName, messageId, line, dropReason, channelId);
		if (delivered)
		{
			s_RttRpcDelivered = s_RttRpcDelivered + 1;
			Print(string.Format("[RTT] uid=%1 inject=ok recipient=%2", messageId, recipientPlayerId));
		}
		else
		{
			s_RttRpcDropped = s_RttRpcDropped + 1;
			TrackDropReason(dropReason);
			Print(string.Format("[RTT] uid=%1 inject=fail reason=%2 recipient=%3", messageId, dropReason, recipientPlayerId));
		}

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.RTT_AckTranslatedChat(recipientPlayerId, messageId, delivered, dropReason);

		MaybePrintRttRpcStats();
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RTT_AckTranslatedChat(string recipientPlayerId, string messageId, bool delivered, string dropReason)
	{
		if (!Replication.IsServer())
			return;

		if (delivered)
			s_RttRpcDelivered = s_RttRpcDelivered + 1;
		else
		{
			s_RttRpcDropped = s_RttRpcDropped + 1;
			TrackDropReason(dropReason);
		}

		MaybePrintRttRpcStats();
	}

	static int RTT_GetRpcSent()
	{
		return s_RttRpcSent;
	}

	static int RTT_GetRpcDelivered()
	{
		return s_RttRpcDelivered;
	}

	static int RTT_GetRpcDropped()
	{
		return s_RttRpcDropped;
	}

	static string RTT_GetDropReasonSummary()
	{
		string reasons = "";
		if (s_RttDropReasonKeys)
		{
			for (int i = 0; i < s_RttDropReasonKeys.Count(); i++)
			{
				if (reasons != "")
					reasons = reasons + ", ";

				reasons = reasons + s_RttDropReasonKeys[i] + "=" + s_RttDropReasonCounts[i].ToString();
			}
		}

		return reasons;
	}

	protected void TrackDropReason(string reason)
	{
		if (reason == "")
			reason = "UNKNOWN";

		if (!s_RttDropReasonKeys)
			s_RttDropReasonKeys = new array<string>();

		if (!s_RttDropReasonCounts)
			s_RttDropReasonCounts = new array<int>();

		int idx = s_RttDropReasonKeys.Find(reason);
		if (idx >= 0)
		{
			s_RttDropReasonCounts[idx] = s_RttDropReasonCounts[idx] + 1;
			return;
		}

		s_RttDropReasonKeys.Insert(reason);
		s_RttDropReasonCounts.Insert(1);
	}

	protected void MaybePrintRttRpcStats()
	{
		int total = s_RttRpcDelivered + s_RttRpcDropped;
		if (total == 0)
			return;

		if ((total % 20) != 0)
			return;

		string reasons = "";
		if (s_RttDropReasonKeys)
		{
			for (int i = 0; i < s_RttDropReasonKeys.Count(); i++)
			{
				if (reasons != "")
					reasons = reasons + ",";

				reasons = reasons + s_RttDropReasonKeys[i] + "=" + s_RttDropReasonCounts[i].ToString();
			}
		}

		Print("[RTT] RPC stats sent=" + s_RttRpcSent + " delivered=" + s_RttRpcDelivered + " dropped=" + s_RttRpcDropped + " reasons=" + reasons);
	}

	override void OnPlayerConnected(int playerId)
	{
		super.OnPlayerConnected(playerId);
		RTT_Module.GetInstance().OnPlayerConnected(playerId);
	}

	override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		super.OnPlayerDisconnected(playerId, cause, timeout);
		RTT_Module.GetInstance().OnPlayerDisconnected(playerId);
	}
}
