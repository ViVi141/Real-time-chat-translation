class RTT_TranslationOrchestrator
{
	protected ref RTT_Config m_Config;
	protected ref RTT_TranslationCache m_Cache;
	protected ref RTT_RateLimiter m_RateLimiter;
	protected ref RTT_PlayerPreferenceStore m_Preferences;
	protected ref RTT_ChannelAudienceResolver m_AudienceResolver;
	protected ref RTT_TranslationProvider m_Provider;

	void RTT_TranslationOrchestrator(RTT_Config config, RTT_TranslationProvider provider)
	{
		m_Config = config;
		m_Provider = provider;
		m_Cache = new RTT_TranslationCache(config.CacheCapacity);
		m_RateLimiter = new RTT_RateLimiter(config.RateLimitWindowMs, config.RateLimitMaxRequests);
		m_Preferences = new RTT_PlayerPreferenceStore();
		m_AudienceResolver = new RTT_ChannelAudienceResolver();

		if (m_Config.EnablePersistentTranslationCache)
			m_Cache.LoadFromProfile();
	}

	void UpsertPlayerPreference(string playerId, string language, bool enabled = true, bool showOriginal = false)
	{
		m_Preferences.SetPreference(playerId, language, enabled, showOriginal);
	}

	void RemovePlayerPreference(string playerId)
	{
		m_Preferences.RemoveByPlayerId(playerId);
	}

	void ProcessIncomingChat(RTT_ChatEnvelope envelope, int nowMs, out array<ref RTT_ClientDelivery> deliveries)
	{
		deliveries = new array<ref RTT_ClientDelivery>();
		if (!IsChannelEnabled(envelope.Channel))
			return;

		array<ref RTT_PlayerLanguagePreference> recipients;
		m_AudienceResolver.ResolveRecipients(envelope, m_Preferences, recipients);

		array<string> preparedLanguages = new array<string>();
		array<ref RTT_TranslationResult> preparedResults = new array<ref RTT_TranslationResult>();

		for (int i = 0; i < recipients.Count(); i++)
		{
			RTT_PlayerLanguagePreference pref = recipients[i];
			RTT_ClientDelivery delivery = BuildDeliveryForPlayer(envelope, pref, nowMs, preparedLanguages, preparedResults);
			deliveries.Insert(delivery);
		}
	}

	protected RTT_ClientDelivery BuildDeliveryForPlayer(RTT_ChatEnvelope envelope, RTT_PlayerLanguagePreference pref, int nowMs, array<string> preparedLanguages, array<ref RTT_TranslationResult> preparedResults)
	{
		RTT_ClientDelivery delivery = new RTT_ClientDelivery();
		delivery.RecipientPlayerId = pref.OwnerPlayerId;

		if (pref.OwnerPlayerId == envelope.SenderId)
		{
			delivery.Result = BuildOriginalOnly(envelope, pref.PreferredLanguage, nowMs);
			return delivery;
		}

		string targetLanguage = pref.PreferredLanguage;
		delivery.Result = GetPreparedResultForLanguage(envelope, targetLanguage, nowMs, preparedLanguages, preparedResults);
		return delivery;
	}

	protected RTT_TranslationResult GetPreparedResultForLanguage(RTT_ChatEnvelope envelope, string targetLanguage, int nowMs, array<string> preparedLanguages, array<ref RTT_TranslationResult> preparedResults)
	{
		int existing = preparedLanguages.Find(targetLanguage);
		if (existing >= 0)
			return preparedResults[existing];

		string sourceLanguage = m_Config.DefaultSourceLanguage;
		string cacheKey = BuildCacheKey(envelope.OriginalText, sourceLanguage, targetLanguage);

		RTT_TranslationResult cached;
		if (m_Cache.TryGet(cacheKey, nowMs, cached))
		{
			preparedLanguages.Insert(targetLanguage);
			preparedResults.Insert(cached);
			return cached;
		}

		if (!m_RateLimiter.Allow(envelope.SenderId, nowMs))
		{
			RTT_TranslationResult limited = BuildFailure(envelope, sourceLanguage, targetLanguage, nowMs, "RATE_LIMITED", "Too many messages from sender");
			preparedLanguages.Insert(targetLanguage);
			preparedResults.Insert(limited);
			return limited;
		}

		RTT_TranslationResult translated = BuildPendingTranslation(envelope, sourceLanguage, targetLanguage, nowMs, cacheKey);
		preparedLanguages.Insert(targetLanguage);
		preparedResults.Insert(translated);
		return translated;
	}

	protected RTT_TranslationResult BuildPendingTranslation(RTT_ChatEnvelope envelope, string sourceLanguage, string targetLanguage, int nowMs, string cacheKey)
	{
		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = envelope.MessageId;
		result.OriginalText = envelope.OriginalText;
		result.SourceLanguage = sourceLanguage;
		result.TargetLanguage = targetLanguage;
		result.CompletedAtMs = nowMs;

		RTT_TranslationRequest request = new RTT_TranslationRequest();
		request.MessageId = envelope.MessageId;
		request.SourceText = envelope.OriginalText;
		request.SourceLanguage = sourceLanguage;
		request.TargetLanguage = targetLanguage;
		request.ContextTag = "chat";

		RTT_InlineTranslateCallback callback = new RTT_InlineTranslateCallback(result, m_Cache, cacheKey, m_Config.CacheTtlMs, nowMs, m_Config.EnablePersistentTranslationCache);
		m_Provider.Translate(request, callback);
		return result;
	}

	protected RTT_TranslationResult BuildOriginalOnly(RTT_ChatEnvelope envelope, string language, int nowMs)
	{
		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = envelope.MessageId;
		result.OriginalText = envelope.OriginalText;
		result.TranslatedText = envelope.OriginalText;
		result.SourceLanguage = language;
		result.TargetLanguage = language;
		result.State = RTT_TRANSLATION_STATE_ORIGINAL;
		result.CompletedAtMs = nowMs;
		return result;
	}

	protected RTT_TranslationResult BuildFailure(RTT_ChatEnvelope envelope, string sourceLanguage, string targetLanguage, int nowMs, string code, string message)
	{
		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = envelope.MessageId;
		result.OriginalText = envelope.OriginalText;
		result.TranslatedText = envelope.OriginalText;
		result.SourceLanguage = sourceLanguage;
		result.TargetLanguage = targetLanguage;
		result.State = RTT_TRANSLATION_STATE_FAILED;
		result.ErrorCode = code;
		result.ErrorMessage = message;
		result.CompletedAtMs = nowMs;
		return result;
	}

	protected string BuildCacheKey(string text, string srcLang, string tgtLang)
	{
		return srcLang + "|" + tgtLang + "|" + text;
	}

	protected bool IsChannelEnabled(int channel)
	{
		if (channel == RTT_MESSAGE_CHANNEL_GLOBAL)
			return m_Config.EnableChannelGlobal;

		if (channel == RTT_MESSAGE_CHANNEL_TEAM)
			return m_Config.EnableChannelTeam;

		if (channel == RTT_MESSAGE_CHANNEL_DIRECT)
			return m_Config.EnableChannelDirect;

		return true;
	}

	void SetChannelEnabled(string channelName, bool enabled)
	{
		string lower = channelName;
		lower.ToLower();

		if (lower == "global")
		{
			m_Config.EnableChannelGlobal = enabled;
			return;
		}

		if (lower == "team")
		{
			m_Config.EnableChannelTeam = enabled;
			return;
		}

		if (lower == "direct")
		{
			m_Config.EnableChannelDirect = enabled;
			return;
		}
	}

	string GetChannelPolicySummary()
	{
		return "global=" + BoolText(m_Config.EnableChannelGlobal) + ", team=" + BoolText(m_Config.EnableChannelTeam) + ", direct=" + BoolText(m_Config.EnableChannelDirect);
	}

	void ClearTranslationCache(bool clearPersisted = false)
	{
		m_Cache.Clear(clearPersisted);
	}

	void ReloadPersistentCache()
	{
		m_Cache.LoadFromProfile();
	}

	int GetCacheEntryCount()
	{
		return m_Cache.Count();
	}

	protected string BoolText(bool value)
	{
		if (value)
			return "on";

		return "off";
	}
}

class RTT_InlineTranslateCallback : RTT_TranslationCallback
{
	protected ref RTT_TranslationResult m_Target;
	protected ref RTT_TranslationCache m_Cache;
	protected string m_CacheKey;
	protected int m_TtlMs;
	protected int m_NowMs;
	protected bool m_EnablePersistentCache;

	void RTT_InlineTranslateCallback(RTT_TranslationResult target, RTT_TranslationCache cache, string cacheKey, int ttlMs, int nowMs, bool enablePersistentCache = false)
	{
		m_Target = target;
		m_Cache = cache;
		m_CacheKey = cacheKey;
		m_TtlMs = ttlMs;
		m_NowMs = nowMs;
		m_EnablePersistentCache = enablePersistentCache;
	}

	override void OnSuccess(RTT_TranslationResult result)
	{
		m_Target.TranslatedText = result.TranslatedText;
		m_Target.State = result.State;
		m_Target.ErrorCode = result.ErrorCode;
		m_Target.ErrorMessage = result.ErrorMessage;
		m_Target.CompletedAtMs = result.CompletedAtMs;

		if (result.State == RTT_TRANSLATION_STATE_TRANSLATED)
		{
			m_Cache.Put(m_CacheKey, m_Target, m_TtlMs, m_NowMs);
			if (m_EnablePersistentCache)
				m_Cache.SaveToProfile();
		}
	}

	override void OnFailure(string errorCode, string message)
	{
		m_Target.TranslatedText = m_Target.OriginalText;
		m_Target.State = RTT_TRANSLATION_STATE_FAILED;
		m_Target.ErrorCode = errorCode;
		m_Target.ErrorMessage = message;
	}
}
