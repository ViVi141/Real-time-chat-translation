class RTT_HeartbeatCallbackResetCircuit : RTT_HeartbeatCallback
{
	override void OnHeartbeatDone(bool success)
	{
		if (success)
		{
			RTT_OpenAIProvider_Stub.ResetCircuitBreaker();
			Print("[RTT] heartbeat ok");
		}
		else
			Print("[RTT] heartbeat fail");
	}
}

class RTT_Module
{
	protected static ref RTT_Module s_Instance;

	protected ref RTT_Config m_Config;
	protected ref RTT_TranslationTransport m_Transport;
	protected ref RTT_TranslationOrchestrator m_Orchestrator;
	protected ref RTT_HeartbeatCallback m_HeartbeatCallback;
	protected int m_LastConfigHash;
	protected ref array<string> m_PlayerIds;
	protected ref array<string> m_PlayerUids;
	protected ref array<string> m_UidLanguageKeys;
	protected ref array<string> m_UidLanguageValues;
	protected ref array<string> m_AdminCachePlayerIds;
	protected ref array<int> m_AdminCacheIsAdmin;
	protected static const int RTT_ADMIN_CACHE_MAX = 64;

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
		m_Transport = new RTT_TranslationTransport();
		m_Orchestrator = new RTT_TranslationOrchestrator(m_Config, new RTT_OpenAIProvider_Stub(m_Config, m_Transport));
		m_HeartbeatCallback = new RTT_HeartbeatCallbackResetCircuit();
		m_PlayerIds = new array<string>();
		m_PlayerUids = new array<string>();
		m_UidLanguageKeys = new array<string>();
		m_UidLanguageValues = new array<string>();
		m_AdminCachePlayerIds = new array<string>();
		m_AdminCacheIsAdmin = new array<int>();

		// Only run config watcher and heartbeat on server; client uses module only for local language pref and RPC.
		if (Replication.IsServer())
		{
			StartConfigWatcher();
			StartHeartbeat();
		}
	}

	void ~RTT_Module()
	{
		StopConfigWatcher();
		StopHeartbeat();
	}

	void UpsertPlayerLanguage(string playerId, string language, bool enabled = true, bool showOriginal = false)
	{
		m_Orchestrator.UpsertPlayerPreference(playerId, language, enabled, showOriginal);

		string uid = GetUidByPlayerId(playerId);
		if (uid != "")
			UpsertUidLanguage(uid, language);
	}

	string GetPlayerLanguage(string playerId)
	{
		if (!m_Orchestrator)
			return "";
		return m_Orchestrator.GetPreferredLanguage(playerId);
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
		ClearAdminCacheForPlayer(playerIdStr);
		Print("[RTT] Player disconnected: id=" + playerIdStr);
	}

	void HandleIncomingChat(RTT_ChatEnvelope envelope, int nowMs, out array<ref RTT_ClientDelivery> deliveries, RTT_AdminMultiLangReady onAdminMultiLangReady = null)
	{
		bool isSenderAdmin = IsPlayerAdmin(envelope.SenderId);
		m_Orchestrator.ProcessIncomingChat(envelope, nowMs, deliveries, isSenderAdmin, onAdminMultiLangReady, onAdminMultiLangReady);
	}

	bool HandleRuntimeCommand(string issuerPlayerId, string rawMessage, out string response)
	{
		response = "";
		array<string> tokens = {};
		rawMessage.Split(" ", tokens, true);
		NormalizeTokens(tokens);
		if (tokens.Count() == 0)
			return false;

		string root = tokens[0];
		root.ToLower();
		if (root != "#rtt" && root != "rtt")
			return false;

		return HandleRuntimeCommandFromArgv(tokens, issuerPlayerId, response);
	}

	bool HandleRuntimeCommandFromArgv(array<string> argv, string issuerPlayerId, out string response)
	{
		response = "";
		if (argv.Count() == 0)
			return false;

		string root = argv[0];
		root.ToLower();
		if (root != "#rtt" && root != "rtt")
			return false;

		if (argv.Count() == 1)
		{
			response = "(RTT) Commands: #rtt status | #rtt stats | #rtt translation <on|off> | #rtt channel <global|group|faction|vehicle|local|direct> <on|off> | #rtt cache <clear|clearall|reload> | #rtt reload | #rtt reset | #rtt lang <code>";
			return true;
		}

		string action = argv[1];
		action.ToLower();

		if (action == "translation")
		{
			if (argv.Count() < RTT_ETranslationArgs.RTTA_END)
			{
				string transState;
				if (m_Config.EnableTranslation)
					transState = "on";
				else
					transState = "off";
				response = "(RTT) translation=" + transState + " (use #rtt translation on|off)";
				return true;
			}
			string onOff = argv[RTT_ETranslationArgs.RTTA_ONOFF];
			onOff.ToLower();
			if (onOff == "on")
			{
				m_Config.EnableTranslation = true;
				response = "(RTT) Translation enabled.";
				return true;
			}
			if (onOff == "off")
			{
				m_Config.EnableTranslation = false;
				response = "(RTT) Translation disabled (no API calls).";
				return true;
			}
			response = "(RTT) Use #rtt translation on | off";
			return true;
		}

		if (action == "status")
		{
			string transState;
			if (m_Config.EnableTranslation)
				transState = "on";
			else
				transState = "off";
			response = "(RTT) translation=" + transState + ", model=" + m_Config.OpenAIModel + ", cache=" + m_Orchestrator.GetCacheEntryCount().ToString() + ", channels=" + m_Orchestrator.GetChannelPolicySummary();
			return true;
		}

		if (action == "stats")
		{
			int sent = SCR_BaseGameMode.RTT_GetRpcSent();
			int delivered = SCR_BaseGameMode.RTT_GetRpcDelivered();
			int dropped = SCR_BaseGameMode.RTT_GetRpcDropped();
			string reasons = SCR_BaseGameMode.RTT_GetDropReasonSummary();
			response = "(RTT) RPC sent=" + sent.ToString() + " delivered=" + delivered.ToString() + " dropped=" + dropped.ToString();
			if (reasons != "")
				response = response + " | drop_reasons: " + reasons;

			return true;
		}

		if (action == "reload")
		{
			m_Config.LoadFromProfile();
			m_LastConfigHash = m_Config.GetProfileHash();
			RTT_OpenAIProvider_Stub.ResetCircuitBreaker();
			response = "(RTT) Config reloaded from profile. Circuit breaker reset.";
			return true;
		}

		if (action == "reset")
		{
			RTT_OpenAIProvider_Stub.ResetCircuitBreaker();
			response = "(RTT) Circuit breaker reset. Translation will be retried.";
			return true;
		}

		if (action == "lang")
		{
			if (argv.Count() < RTT_ELangArgs.RTLA_END)
			{
				response = "(RTT) Usage: #rtt lang <language-code>";
				return true;
			}

			string language = argv[RTT_ELangArgs.RTLA_CODE];
			UpsertPlayerLanguage(issuerPlayerId, language, true, false);
			response = "(RTT) Your language is now: " + language;
			return true;
		}

		if (action == "channel")
		{
			if (argv.Count() < RTT_EChannelArgs.RTCHA_END)
			{
				response = "(RTT) Usage: #rtt channel <global|group|faction|vehicle|local|direct> <on|off>";
				return true;
			}

			string channelName = argv[RTT_EChannelArgs.RTCHA_CHANNEL];
			string switchToken = argv[RTT_EChannelArgs.RTCHA_ONOFF];
			channelName.ToLower();
			switchToken.ToLower();

			if (channelName == "team")
				channelName = "group";

			if (channelName != "global" && channelName != "group" && channelName != "faction" && channelName != "vehicle" && channelName != "local" && channelName != "direct")
			{
				response = "(RTT) Invalid channel. Use global/group/faction/vehicle/local/direct.";
				return true;
			}

			if (switchToken != "on" && switchToken != "off")
			{
				response = "(RTT) Invalid switch. Use on/off.";
				return true;
			}

			bool enabled = (switchToken == "on");
			m_Orchestrator.SetChannelEnabled(channelName, enabled);
			m_Config.SaveToProfile();
			m_LastConfigHash = m_Config.GetProfileHash();
			response = "(RTT) Channel " + channelName + " set to " + switchToken + ". Current: " + m_Orchestrator.GetChannelPolicySummary();
			return true;
		}

		if (action == "cache")
		{
			if (argv.Count() < RTT_ECacheArgs.RTCEA_END)
			{
				response = "(RTT) Usage: #rtt cache <clear|clearall|reload>";
				return true;
			}

			string cacheAction = argv[RTT_ECacheArgs.RTCEA_ACTION];
			cacheAction.ToLower();

			if (cacheAction == "clear")
			{
				m_Orchestrator.ClearTranslationCache(false);
				response = "(RTT) In-memory translation cache cleared.";
				return true;
			}

			if (cacheAction == "clearall")
			{
				m_Orchestrator.ClearTranslationCache(true);
				response = "(RTT) Translation cache cleared (memory + persisted file).";
				return true;
			}

			if (cacheAction == "reload")
			{
				m_Orchestrator.ReloadPersistentCache();
				response = "(RTT) Persistent cache reloaded. entries=" + m_Orchestrator.GetCacheEntryCount().ToString();
				return true;
			}

			response = "(RTT) Unknown cache action. Use clear/clearall/reload.";
			return true;
		}

		response = "(RTT) Unknown command. Try #rtt";
		return true;
	}

	//! Only cache "not admin" so that when a player loses admin we re-check and stop giving them admin perks (e.g. three-language summary).
	bool IsPlayerAdmin(string playerId)
	{
		if (!Replication.IsServer())
			return false;

		int playerIdInt = playerId.ToInt();
		if (playerIdInt <= 0)
			return false;

		if (m_Config.IsPlayerInRTTAdminList(playerId))
			return true;

		string uid = GetUidByPlayerId(playerId);
		if (uid != "" && m_Config.IsUidInRTTAdminList(uid))
			return true;

		int cached = GetCachedAdmin(playerId);
		if (cached == 0)
			return false;

		PlayerManager playerManager = GetGame().GetPlayerManager();
		if (playerManager)
		{
			if (playerManager.HasPlayerRole(playerIdInt, EPlayerRole.ADMINISTRATOR) || playerManager.HasPlayerRole(playerIdInt, EPlayerRole.SESSION_ADMINISTRATOR))
			{
				SetCachedAdmin(playerId, true);
				return true;
			}
		}

		SCR_PlayerListedAdminManagerComponent manager = GetAdminManager();
		if (!manager)
		{
			SetCachedAdmin(playerId, false);
			return false;
		}

		bool isAdmin = manager.IsPlayerOnAdminList(playerIdInt);
		SetCachedAdmin(playerId, isAdmin);
		return isAdmin;
	}

	protected SCR_PlayerListedAdminManagerComponent GetAdminManager()
	{
		return SCR_PlayerListedAdminManagerComponent.GetInstance();
	}

	protected int GetCachedAdmin(string playerId)
	{
		if (!m_AdminCachePlayerIds)
			return -1;

		int idx = m_AdminCachePlayerIds.Find(playerId);
		if (idx < 0)
			return -1;

		return m_AdminCacheIsAdmin[idx];
	}

	protected void SetCachedAdmin(string playerId, bool isAdmin)
	{
		if (!m_AdminCachePlayerIds)
			return;

		int idx = m_AdminCachePlayerIds.Find(playerId);
		if (idx >= 0)
		{
			int v = 0;
			if (isAdmin)
				v = 1;
			m_AdminCacheIsAdmin[idx] = v;
			return;
		}

		if (m_AdminCachePlayerIds.Count() >= RTT_ADMIN_CACHE_MAX)
		{
			m_AdminCachePlayerIds.RemoveOrdered(0);
			m_AdminCacheIsAdmin.RemoveOrdered(0);
		}

		int v = 0;
		if (isAdmin)
			v = 1;
		m_AdminCachePlayerIds.Insert(playerId);
		m_AdminCacheIsAdmin.Insert(v);
	}

	protected void ClearAdminCacheForPlayer(string playerId)
	{
		if (!m_AdminCachePlayerIds)
			return;

		int idx = m_AdminCachePlayerIds.Find(playerId);
		if (idx < 0)
			return;

		m_AdminCachePlayerIds.RemoveOrdered(idx);
		m_AdminCacheIsAdmin.RemoveOrdered(idx);
	}

	protected void ClearAdminCache()
	{
		if (m_AdminCachePlayerIds)
			m_AdminCachePlayerIds.Clear();

		if (m_AdminCacheIsAdmin)
			m_AdminCacheIsAdmin.Clear();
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

	protected void StartHeartbeat()
	{
		if (!m_Config || m_Config.HeartbeatIntervalMs <= 0)
			return;

		ScriptCallQueue queue = GetGame().GetCallqueue();
		if (!queue)
			return;

		queue.Remove(RunHeartbeat);
		queue.CallLater(RunHeartbeat, m_Config.HeartbeatIntervalMs, true);
	}

	protected void StopHeartbeat()
	{
		ScriptCallQueue queue = GetGame().GetCallqueue();
		if (!queue)
			return;

		queue.Remove(RunHeartbeat);
	}

	protected void RunHeartbeat()
	{
		if (!m_Config || !m_Transport || !m_HeartbeatCallback || m_Config.HeartbeatIntervalMs <= 0)
			return;

		Print(string.Format("[RTT] heartbeat check (interval=%1ms)", m_Config.HeartbeatIntervalMs.ToString()));
		m_Transport.RunHeartbeat(m_Config, m_HeartbeatCallback);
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
		ClearAdminCache();
		RTT_OpenAIProvider_Stub.ResetCircuitBreaker();
		StopHeartbeat();
		StartHeartbeat();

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
