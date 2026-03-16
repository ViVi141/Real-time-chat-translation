modded class SCR_BaseGameMode
{
	protected static int s_RttRpcSent;
	protected static int s_RttRpcDelivered;
	protected static int s_RttRpcDropped;
	protected static ref array<string> s_RttDropReasonKeys;
	protected static ref array<int> s_RttDropReasonCounts;

	void RTT_SendTranslatedChatRpc(string recipientPlayerId, string senderId, string senderName, string messageId, string line)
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

		Rpc(RpcDo_RTT_DeliverTranslatedChat, recipientPlayerId, senderId, senderName, messageId, line);
		MaybePrintRttRpcStats();
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_RTT_DeliverTranslatedChat(string recipientPlayerId, string senderId, string senderName, string messageId, string line)
	{
		string dropReason;
		bool delivered = RTT_ChatIntegration.TryInjectLocalTranslatedMessage(recipientPlayerId, senderId, senderName, messageId, line, dropReason);
		if (delivered)
			s_RttRpcDelivered = s_RttRpcDelivered + 1;
		else
		{
			s_RttRpcDropped = s_RttRpcDropped + 1;
			TrackDropReason(dropReason);
		}

		MaybePrintRttRpcStats();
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
