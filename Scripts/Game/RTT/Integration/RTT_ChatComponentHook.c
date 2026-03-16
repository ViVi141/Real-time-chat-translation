modded class SCR_ChatComponent
{
	protected static ref RTT_Module s_RTT_Module;
	protected static ref RTT_ChatIntegration s_RTT_Integration;
	protected static int s_RTT_MessageCounter;
	protected static bool s_ClientLanguageReported;

	override void OnNewMessage(string msg, int channelId, int senderId)
	{
		super.OnNewMessage(msg, channelId, senderId);
		RouteIncomingMessage(msg, channelId, senderId);
	}

	override void OnNewPrivateMessage(string msg, int senderId, int receiverId)
	{
		super.OnNewPrivateMessage(msg, senderId, receiverId);
		RouteIncomingMessage(msg, RTT_MESSAGE_CHANNEL_DIRECT, senderId, receiverId.ToString());
	}

	protected string GetRttCommandFromMessage(string msg)
	{
		string t = msg.Trim();
		if (t.Length() >= 4 && t.Substring(0, 4) == "#rtt")
			return t;

		int idx = t.IndexOf("#rtt");
		if (idx >= 0)
			return t.Substring(idx, t.Length() - idx);

		return "";
	}

	protected void RouteIncomingMessage(string msg, int channelId, int senderId, string targetPlayerId = "")
	{
		if (msg == "")
			return;

		string rttCmd = GetRttCommandFromMessage(msg);
		if (!Replication.IsServer() && rttCmd != "")
		{
			SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (gameMode)
				gameMode.RTT_RequestRuntimeCommand(GetLocalPlayerId().ToString(), rttCmd);
			return;
		}

		if (rttCmd != "")
		{
			if (TryHandleRuntimeCommand(rttCmd, senderId))
				return;
		}
		else if (TryHandleRuntimeCommand(msg, senderId))
			return;

		RTT_ChatIntegration integration = GetIntegration();
		if (!integration)
			return;

		s_RTT_MessageCounter = s_RTT_MessageCounter + 1;

		string senderIdStr = senderId.ToString();
		string messageId = "rtt_" + senderIdStr + "_" + s_RTT_MessageCounter.ToString();
		int nowMs = s_RTT_MessageCounter;
		string senderName = ResolveSenderName(senderId);

		int localId = GetLocalPlayerId();
		if (!Replication.IsServer())
		{
			if (senderId == localId)
			{
				SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
				if (gameMode)
					gameMode.RTT_RequestTranslationFromClient(messageId, senderIdStr, senderName, msg, channelId, targetPlayerId);
			}
			return;
		}

		integration.OnChatMessageReceived(messageId, senderIdStr, senderName, msg, channelId, nowMs, targetPlayerId);
	}

	protected bool TryHandleRuntimeCommand(string msg, int senderId)
	{
		if (msg.Length() <= 0)
			return false;

		if (msg.Substring(0, 1) != "/")
			return false;

		if (!Replication.IsServer())
			return true;

		string senderIdStr = senderId.ToString();

		RTT_Module module = RTT_Module.GetInstance();
		if (!module)
			return true;

		if (!module.IsPlayerAdmin(senderIdStr))
		{
			SendRuntimeFeedbackToPlayer(senderIdStr, "[RTT] Permission denied. Admin required.");
			return true;
		}

		string response;
		if (!module.HandleRuntimeCommand(senderIdStr, msg, response))
			return true;

		SendRuntimeFeedbackToPlayer(senderIdStr, response);
		return true;
	}

	protected void SendRuntimeFeedbackToPlayer(string recipientPlayerId, string line)
	{
		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (!gameMode)
			return;

		s_RTT_MessageCounter = s_RTT_MessageCounter + 1;
		string messageId = "rtt_cmd_srv_" + s_RTT_MessageCounter.ToString();
		gameMode.RTT_SendTranslatedChatRpc(recipientPlayerId, "0", "RTT", messageId, line, RTT_MESSAGE_CHANNEL_GLOBAL);
	}

	protected string ResolveSenderName(int senderId)
	{
		ChimeraGame game = ChimeraGame.Cast(GetGame());
		if (!game)
			return senderId.ToString();

		PlayerManager playerManager = game.GetPlayerManager();
		if (!playerManager)
			return senderId.ToString();

		string name = playerManager.GetPlayerName(senderId);
		if (name == "")
			return senderId.ToString();

		return name;
	}

	protected string GetClientLanguageCode()
	{
		string lang;
		WidgetManager.GetLanguage(lang);
		if (lang.IsEmpty())
			return "en";
		return lang;
	}

	protected void ReportClientLanguageToServerOnce()
	{
		if (Replication.IsServer())
			return;
		if (s_ClientLanguageReported)
			return;

		int localPlayerId = GetLocalPlayerId();
		if (localPlayerId < 0)
			return;

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (!gameMode)
			return;

		string lang = GetClientLanguageCode();
		gameMode.RTT_ReportClientLanguage(localPlayerId.ToString(), lang);
		s_ClientLanguageReported = true;
	}

	protected RTT_ChatIntegration GetIntegration()
	{
		if (!s_RTT_Module)
			s_RTT_Module = RTT_Module.GetInstance();

		if (!s_RTT_Integration)
			s_RTT_Integration = new RTT_ChatIntegration(s_RTT_Module);

		int localPlayerId = GetLocalPlayerId();
		if (localPlayerId >= 0)
		{
			string localPlayer = localPlayerId.ToString();
			string lang = GetClientLanguageCode();
			s_RTT_Module.UpsertPlayerLanguage(localPlayer, lang, true, false);
			ReportClientLanguageToServerOnce();
		}

		return s_RTT_Integration;
	}

	protected int GetLocalPlayerId()
	{
		PlayerController playerController = GetGame().GetPlayerController();
		if (!playerController)
			return -1;

		return playerController.GetPlayerId();
	}
}
