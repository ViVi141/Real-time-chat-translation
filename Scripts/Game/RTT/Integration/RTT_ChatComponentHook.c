modded class SCR_ChatComponent
{
	protected static ref RTT_Module s_RTT_Module;
	protected static ref RTT_ChatIntegration s_RTT_Integration;
	protected static int s_RTT_MessageCounter;
	protected static bool s_ClientLanguageReported;

	override void OnNewMessage(string msg, int channelId, int senderId)
	{
		super.OnNewMessage(msg, channelId, senderId);
		if (msg != "" && msg.Length() <= 128)
			Print(string.Format("[RTT] OnNewMessage: len=%1 ch=%2 sender=%3", msg.Length().ToString(), channelId.ToString(), senderId.ToString()));
		RouteIncomingMessage(msg, channelId, senderId);
	}

	override void OnNewPrivateMessage(string msg, int senderId, int receiverId)
	{
		super.OnNewPrivateMessage(msg, senderId, receiverId);
		RouteIncomingMessage(msg, RTT_MESSAGE_CHANNEL_DIRECT, senderId, receiverId.ToString());
	}

	//! SendMessage/SendPrivateMessage are proto external in base and cannot be overridden (multiple declaration error).

	//! DS path: RPC on this component (player entity) so server receives it. senderLang = client's current language so DS uses it immediately (no race with ReportClientLanguage).
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RTT_RequestTranslationFromClient(string messageId, string senderId, string senderName, string senderLang, string text, int channelId, string targetPlayerId)
	{
		if (!Replication.IsServer())
			return;

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.RTT_ProcessChatFromClient(messageId, senderId, senderName, senderLang, text, channelId, targetPlayerId);
	}

	void SendRTT_RequestTranslationFromClient(string messageId, string senderId, string senderName, string text, int channelId, string targetPlayerId)
	{
		string senderLang = GetClientLanguageCode();
		Rpc(RTT_RequestTranslationFromClient, messageId, senderId, senderName, senderLang, text, channelId, targetPlayerId);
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
				gameMode.SendRTT_RequestRuntimeCommand(GetLocalPlayerId().ToString(), rttCmd);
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
		{
			Print("[RTT] RouteIncomingMessage: GetIntegration() null, skip.");
			return;
		}

		s_RTT_MessageCounter = s_RTT_MessageCounter + 1;

		string senderIdStr = senderId.ToString();
		string messageId = "rtt_" + senderIdStr + "_" + s_RTT_MessageCounter.ToString();
		int nowMs = s_RTT_MessageCounter;
		string senderName = ResolveSenderName(senderId);

		int localId = GetLocalPlayerId();
		bool isServer = Replication.IsServer();
		Print(string.Format("[RTT] RouteIncomingMessage: isServer=%1 senderId=%2 localId=%3 channel=%4 (self=%5)",
			isServer.ToString(), senderIdStr, localId.ToString(), channelId.ToString(), (senderId == localId).ToString()));

		if (!isServer)
		{
			if (senderId == localId)
			{
				SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
				Print(string.Format("[RTT] Client sending chat to server (DS path): uid=%1 channel=%2 lang=%3", messageId, channelId.ToString(), GetClientLanguageCode()));
				SendRTT_RequestTranslationFromClient(messageId, senderIdStr, senderName, msg, channelId, targetPlayerId);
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
			SendRuntimeFeedbackToPlayer(senderIdStr, "(RTT) Permission denied. Admin required.");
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

	//! Normalize UI locale (e.g. "en_us", "zh-CN", "English") to ISO 639-1 two-letter code for translation API.
	protected string NormalizeLanguageCode(string raw)
	{
		if (raw.IsEmpty())
			return "en";

		raw = raw.Trim();
		int sep = raw.IndexOf("_");
		if (sep < 0)
			sep = raw.IndexOf("-");
		if (sep > 0)
			raw = raw.Substring(0, sep);
		raw = raw.Trim();

		if (raw.Length() >= 2)
		{
			string code = raw.Substring(0, 2);
			code.ToLower();
			// Chinese locale often reported as "zh"; "ch" from "Chinese" -> zh
			if (code == "ch")
				return "zh";
			return code;
		}

		// Full name fallbacks (game may return "English", "Chinese", etc.)
		string lower = raw;
		lower.ToLower();
		if (lower.IndexOf("chin") >= 0)
			return "zh";
		if (lower.IndexOf("engl") >= 0)
			return "en";
		if (lower.IndexOf("russ") >= 0)
			return "ru";
		if (lower.IndexOf("german") >= 0)
			return "de";
		if (lower.IndexOf("french") >= 0)
			return "fr";
		if (lower.IndexOf("span") >= 0)
			return "es";
		if (lower.IndexOf("japan") >= 0)
			return "ja";
		if (lower.IndexOf("korean") >= 0)
			return "ko";

		return "en";
	}

	protected string GetClientLanguageCode()
	{
		string lang;
		WidgetManager.GetLanguage(lang);
		return NormalizeLanguageCode(lang);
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
		gameMode.SendRTT_ReportClientLanguage(localPlayerId.ToString(), lang);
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
