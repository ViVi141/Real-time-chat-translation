class RTT_Module
{
	protected static ref RTT_Module s_Instance;

	protected ref RTT_Config m_Config;
	protected ref RTT_TranslationOrchestrator m_Orchestrator;
	protected int m_LastConfigHash;
	protected ref array<string> m_PlayerIds;
	protected ref array<string> m_PlayerUids;
	protected ref array<string> m_UidLanguageKeys;
	protected ref array<string> m_UidLanguageValues;

	static RTT_Module GetInstance()
	{
		if (!s_Instance)
			s_Instance = new RTT_Module();

		return s_Instance;
	}

	void RTT_Module()
	{
		m_Config = new RTT_Config();
		m_Config.LoadFromProfile();
		m_LastConfigHash = m_Config.GetProfileHash();
		m_Orchestrator = new RTT_TranslationOrchestrator(m_Config, new RTT_OpenAIProvider_Stub(m_Config));
		m_PlayerIds = new array<string>();
		m_PlayerUids = new array<string>();
		m_UidLanguageKeys = new array<string>();
		m_UidLanguageValues = new array<string>();
		StartConfigWatcher();
	}

	void ~RTT_Module()
	{
		StopConfigWatcher();
	}

	void UpsertPlayerLanguage(string playerId, string language, bool enabled = true, bool showOriginal = false)
	{
		m_Orchestrator.UpsertPlayerPreference(playerId, language, enabled, showOriginal);

		string uid = GetUidByPlayerId(playerId);
		if (uid != "")
			UpsertUidLanguage(uid, language);
	}

	void OnPlayerConnected(int playerId)
	{
		string playerIdStr = playerId.ToString();
		string uid = "";
		BackendApi backendApi = GetGame().GetBackendApi();
		if (backendApi)
			uid = backendApi.GetPlayerIdentityId(playerId);

		if (uid == "")
			uid = playerIdStr;

		MapPlayerToUid(playerIdStr, uid);

		string language = GetLanguageByUid(uid);
		if (language == "")
			language = m_Config.DefaultTargetLanguage;

		m_Orchestrator.UpsertPlayerPreference(playerIdStr, language, true, false);
		UpsertUidLanguage(uid, language);
		Print("[RTT] Player connected: id=" + playerIdStr + " uid=" + uid + " lang=" + language);
	}

	void OnPlayerDisconnected(int playerId)
	{
		string playerIdStr = playerId.ToString();
		m_Orchestrator.RemovePlayerPreference(playerIdStr);
		RemovePlayerMapping(playerIdStr);
		Print("[RTT] Player disconnected: id=" + playerIdStr);
	}

	void HandleIncomingChat(RTT_ChatEnvelope envelope, int nowMs, out array<ref RTT_ClientDelivery> deliveries)
	{
		m_Orchestrator.ProcessIncomingChat(envelope, nowMs, deliveries);
	}

	bool HandleRuntimeCommand(string issuerPlayerId, string rawMessage, out string response)
	{
		response = "";
		array<string> tokens = {};
		rawMessage.Split(" ", tokens);
		NormalizeTokens(tokens);
		if (tokens.Count() == 0)
			return false;

		string root = tokens[0];
		root.ToLower();
		if (root != "/rtt")
			return false;

		if (tokens.Count() == 1)
		{
			response = "[RTT] Commands: /rtt status | /rtt channel <global|team|direct> <on|off> | /rtt cache <clear|clearall|reload> | /rtt reload | /rtt lang <code>";
			return true;
		}

		string action = tokens[1];
		action.ToLower();

		if (action == "status")
		{
			response = "[RTT] model=" + m_Config.OpenAIModel + ", cache=" + m_Orchestrator.GetCacheEntryCount().ToString() + ", channels=" + m_Orchestrator.GetChannelPolicySummary();
			return true;
		}

		if (action == "reload")
		{
			m_Config.LoadFromProfile();
			m_LastConfigHash = m_Config.GetProfileHash();
			response = "[RTT] Config reloaded from profile.";
			return true;
		}

		if (action == "lang")
		{
			if (tokens.Count() < 3)
			{
				response = "[RTT] Usage: /rtt lang <language-code>";
				return true;
			}

			string language = tokens[2];
			UpsertPlayerLanguage(issuerPlayerId, language, true, false);
			response = "[RTT] Your language is now: " + language;
			return true;
		}

		if (action == "channel")
		{
			if (tokens.Count() < 4)
			{
				response = "[RTT] Usage: /rtt channel <global|team|direct> <on|off>";
				return true;
			}

			string channelName = tokens[2];
			string switchToken = tokens[3];
			channelName.ToLower();
			switchToken.ToLower();

			if (channelName != "global" && channelName != "team" && channelName != "direct")
			{
				response = "[RTT] Invalid channel. Use global/team/direct.";
				return true;
			}

			if (switchToken != "on" && switchToken != "off")
			{
				response = "[RTT] Invalid switch. Use on/off.";
				return true;
			}

			bool enabled = (switchToken == "on");
			m_Orchestrator.SetChannelEnabled(channelName, enabled);
			m_Config.SaveToProfile();
			m_LastConfigHash = m_Config.GetProfileHash();
			response = "[RTT] Channel " + channelName + " set to " + switchToken + ". Current: " + m_Orchestrator.GetChannelPolicySummary();
			return true;
		}

		if (action == "cache")
		{
			if (tokens.Count() < 3)
			{
				response = "[RTT] Usage: /rtt cache <clear|clearall|reload>";
				return true;
			}

			string cacheAction = tokens[2];
			cacheAction.ToLower();

			if (cacheAction == "clear")
			{
				m_Orchestrator.ClearTranslationCache(false);
				response = "[RTT] In-memory translation cache cleared.";
				return true;
			}

			if (cacheAction == "clearall")
			{
				m_Orchestrator.ClearTranslationCache(true);
				response = "[RTT] Translation cache cleared (memory + persisted file).";
				return true;
			}

			if (cacheAction == "reload")
			{
				m_Orchestrator.ReloadPersistentCache();
				response = "[RTT] Persistent cache reloaded. entries=" + m_Orchestrator.GetCacheEntryCount().ToString();
				return true;
			}

			response = "[RTT] Unknown cache action. Use clear/clearall/reload.";
			return true;
		}

		response = "[RTT] Unknown command. Try /rtt";
		return true;
	}

	bool IsPlayerAdmin(string playerId)
	{
		if (!Replication.IsServer())
			return false;

		int playerIdInt = playerId.ToInt();
		if (playerIdInt <= 0)
			return false;

		SCR_PlayerListedAdminManagerComponent manager = SCR_PlayerListedAdminManagerComponent.GetInstance();
		if (!manager)
			return false;

		return manager.IsPlayerOnAdminList(playerIdInt);
	}

	string GetDefaultTargetLanguage()
	{
		return m_Config.DefaultTargetLanguage;
	}

	protected void MapPlayerToUid(string playerId, string uid)
	{
		int idx = m_PlayerIds.Find(playerId);
		if (idx >= 0)
		{
			m_PlayerUids[idx] = uid;
			return;
		}

		m_PlayerIds.Insert(playerId);
		m_PlayerUids.Insert(uid);
	}

	protected void RemovePlayerMapping(string playerId)
	{
		int idx = m_PlayerIds.Find(playerId);
		if (idx < 0)
			return;

		m_PlayerIds.RemoveOrdered(idx);
		m_PlayerUids.RemoveOrdered(idx);
	}

	protected string GetUidByPlayerId(string playerId)
	{
		int idx = m_PlayerIds.Find(playerId);
		if (idx < 0)
			return "";

		return m_PlayerUids[idx];
	}

	protected void UpsertUidLanguage(string uid, string language)
	{
		int idx = m_UidLanguageKeys.Find(uid);
		if (idx >= 0)
		{
			m_UidLanguageValues[idx] = language;
			return;
		}

		m_UidLanguageKeys.Insert(uid);
		m_UidLanguageValues.Insert(language);
	}

	protected string GetLanguageByUid(string uid)
	{
		int idx = m_UidLanguageKeys.Find(uid);
		if (idx < 0)
			return "";

		return m_UidLanguageValues[idx];
	}

	protected void StartConfigWatcher()
	{
		if (!m_Config.EnableAutoReload)
			return;

		ScriptCallQueue queue = GetGame().GetCallqueue();
		if (!queue)
			return;

		queue.Remove(CheckConfigHotReload);
		queue.CallLater(CheckConfigHotReload, m_Config.ConfigReloadIntervalMs, true);
	}

	protected void StopConfigWatcher()
	{
		ScriptCallQueue queue = GetGame().GetCallqueue();
		if (!queue)
			return;

		queue.Remove(CheckConfigHotReload);
	}

	protected void CheckConfigHotReload()
	{
		if (!m_Config.EnableAutoReload)
		{
			StopConfigWatcher();
			return;
		}

		int currentHash = m_Config.GetProfileHash();
		if (currentHash < 0 || currentHash == m_LastConfigHash)
			return;

		string oldModel = m_Config.OpenAIModel;
		string oldBaseUrl = m_Config.OpenAIBaseUrl;

		m_Config.LoadFromProfile();
		m_LastConfigHash = m_Config.GetProfileHash();

		Print("[RTT] Config hot reloaded. Model: " + oldModel + " -> " + m_Config.OpenAIModel + ", BaseUrl: " + oldBaseUrl + " -> " + m_Config.OpenAIBaseUrl);
	}

	protected void NormalizeTokens(array<string> tokens)
	{
		for (int i = tokens.Count() - 1; i >= 0; i--)
		{
			string token = tokens[i];
			token.Replace("\t", "");
			if (token == "")
			{
				tokens.RemoveOrdered(i);
				continue;
			}

			tokens[i] = token;
		}
	}
}
