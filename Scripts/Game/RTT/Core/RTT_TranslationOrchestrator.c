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

	string GetPreferredLanguage(string playerId)
	{
		RTT_PlayerLanguagePreference pref = m_Preferences.GetByPlayerId(playerId);
		if (!pref)
			return "";
		return pref.PreferredLanguage;
	}

	void ProcessIncomingChat(RTT_ChatEnvelope envelope, int nowMs, out array<ref RTT_ClientDelivery> deliveries, bool isSenderAdmin = false, RTT_AdminMultiLangReady onAdminMultiLangReady = null, RTT_AdminMultiLangReady onDeliveryReady = null)
	{
		deliveries = new array<ref RTT_ClientDelivery>();
		if (!IsChannelEnabled(envelope.Channel))
			return;

		if (!m_Config.EnableTranslation)
		{
			DeliverOriginalOnlyToAll(envelope, nowMs, deliveries);
			return;
		}

		array<ref RTT_PlayerLanguagePreference> recipients;
		m_AudienceResolver.ResolveRecipients(envelope, m_Preferences, recipients);

		array<string> distinctLangs = new array<string>();
		GetDistinctTargetLanguagesFromRecipients(recipients, envelope.SenderId, distinctLangs);
		string langSummary = "";
		for (int li = 0; li < distinctLangs.Count(); li++)
		{
			if (li > 0)
				langSummary = langSummary + ",";
			langSummary = langSummary + distinctLangs[li];
		}
		int totalRecipients = 0;
		for (int ri = 0; ri < recipients.Count(); ri++)
		{
			if (recipients[ri].OwnerPlayerId != envelope.SenderId)
				totalRecipients = totalRecipients + 1;
		}
		Print(string.Format("[RTT] uid=%1 language_stats recipients=%2 languages=%3 (%4)", envelope.MessageId, totalRecipients.ToString(), distinctLangs.Count().ToString(), langSummary));

		for (int i = 0; i < recipients.Count(); i++)
		{
			RTT_PlayerLanguagePreference pref = recipients[i];
			if (pref.OwnerPlayerId != envelope.SenderId)
				continue;
			if (isSenderAdmin && onAdminMultiLangReady)
			{
				RTT_AdminMultiLangAggregator aggregator = new RTT_AdminMultiLangAggregator(m_Config, m_Provider, onAdminMultiLangReady);
				aggregator.Start(envelope, nowMs);
			}
			else
			{
				RTT_ClientDelivery delivery = new RTT_ClientDelivery();
				delivery.RecipientPlayerId = pref.OwnerPlayerId;
				delivery.Result = BuildOriginalOnly(envelope, pref.PreferredLanguage, nowMs);
				deliveries.Insert(delivery);
			}
			break;
		}

		string sourceLanguage = m_Config.DefaultSourceLanguage;
		for (int li = 0; li < distinctLangs.Count(); li++)
		{
			string targetLanguage = distinctLangs[li];
			array<string> recipientIds = new array<string>();
			GetRecipientIdsForLanguage(recipients, envelope.SenderId, targetLanguage, recipientIds);
			if (recipientIds.Count() == 0)
				continue;

			string cacheKey = BuildCacheKey(envelope.OriginalText, sourceLanguage, targetLanguage);
			RTT_TranslationResult cached;
			if (m_Cache.TryGet(cacheKey, nowMs, cached))
			{
				for (int ri = 0; ri < recipientIds.Count(); ri++)
				{
					RTT_ClientDelivery delivery = new RTT_ClientDelivery();
					delivery.RecipientPlayerId = recipientIds[ri];
					delivery.Result = cached;
					deliveries.Insert(delivery);
				}
				continue;
			}

			if (!m_RateLimiter.Allow(envelope.SenderId, nowMs))
			{
				RTT_TranslationResult limited = BuildFailure(envelope, sourceLanguage, targetLanguage, nowMs, "RATE_LIMITED", "Too many messages from sender");
				for (int ri = 0; ri < recipientIds.Count(); ri++)
				{
					RTT_ClientDelivery delivery = new RTT_ClientDelivery();
					delivery.RecipientPlayerId = recipientIds[ri];
					delivery.Result = limited;
					deliveries.Insert(delivery);
				}
				continue;
			}

			BuildPendingTranslationWithDeliveryMulti(envelope, sourceLanguage, targetLanguage, nowMs, cacheKey, recipientIds, envelope.SenderId, envelope.SenderName, envelope.MessageId, onDeliveryReady);
		}
	}

	protected void GetDistinctTargetLanguagesFromRecipients(array<ref RTT_PlayerLanguagePreference> recipients, string senderId, out array<string> distinctLangs)
	{
		for (int i = 0; i < recipients.Count(); i++)
		{
			if (recipients[i].OwnerPlayerId == senderId)
				continue;
			string lang = recipients[i].PreferredLanguage;
			if (distinctLangs.Find(lang) < 0)
				distinctLangs.Insert(lang);
		}
	}

	protected void GetRecipientIdsForLanguage(array<ref RTT_PlayerLanguagePreference> recipients, string senderId, string language, out array<string> recipientIds)
	{
		for (int i = 0; i < recipients.Count(); i++)
		{
			if (recipients[i].OwnerPlayerId == senderId)
				continue;
			if (recipients[i].PreferredLanguage == language)
				recipientIds.Insert(recipients[i].OwnerPlayerId);
		}
	}

	protected RTT_ClientDelivery BuildDeliveryForPlayer(RTT_ChatEnvelope envelope, RTT_PlayerLanguagePreference pref, int nowMs, array<string> preparedLanguages, array<ref RTT_TranslationResult> preparedResults, RTT_AdminMultiLangReady onDeliveryReady = null)
	{
		RTT_ClientDelivery delivery = new RTT_ClientDelivery();
		delivery.RecipientPlayerId = pref.OwnerPlayerId;

		if (pref.OwnerPlayerId == envelope.SenderId)
		{
			delivery.Result = BuildOriginalOnly(envelope, pref.PreferredLanguage, nowMs);
			return delivery;
		}

		string targetLanguage = pref.PreferredLanguage;
		string sourceLanguage = m_Config.DefaultSourceLanguage;
		string cacheKey = BuildCacheKey(envelope.OriginalText, sourceLanguage, targetLanguage);

		RTT_TranslationResult cached;
		if (m_Cache.TryGet(cacheKey, nowMs, cached))
		{
			delivery.Result = cached;
			return delivery;
		}

		if (!m_RateLimiter.Allow(envelope.SenderId, nowMs))
		{
			delivery.Result = BuildFailure(envelope, sourceLanguage, targetLanguage, nowMs, "RATE_LIMITED", "Too many messages from sender");
			return delivery;
		}

		if (onDeliveryReady)
		{
			BuildPendingTranslationWithDelivery(envelope, sourceLanguage, targetLanguage, nowMs, cacheKey, pref.OwnerPlayerId, envelope.SenderId, envelope.SenderName, envelope.MessageId, onDeliveryReady);
			return null;
		}

		delivery.Result = GetPreparedResultForLanguage(envelope, targetLanguage, nowMs, preparedLanguages, preparedResults);
		return delivery;
	}

	protected string TruncateForApi(string text)
	{
		int maxLen = m_Config.MaxSourceLength;
		if (maxLen <= 0 || text.Length() <= maxLen)
			return text;
		return text.Substring(0, maxLen);
	}

	protected void BuildPendingTranslationWithDelivery(RTT_ChatEnvelope envelope, string sourceLanguage, string targetLanguage, int nowMs, string cacheKey, string recipientId, string senderId, string senderName, string messageId, RTT_AdminMultiLangReady onDeliveryReady)
	{
		Print(string.Format("[RTT] uid=%1 state=pending_async recipient=%2 src=%3 tgt=%4", messageId, recipientId, sourceLanguage, targetLanguage));

		string sourceToSend = TruncateForApi(envelope.OriginalText);
		RTT_TranslationRequest request = new RTT_TranslationRequest();
		request.MessageId = envelope.MessageId;
		request.SourceText = sourceToSend;
		request.SourceLanguage = sourceLanguage;
		request.TargetLanguage = targetLanguage;
		request.ContextTag = "chat";

		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = envelope.MessageId;
		result.OriginalText = envelope.OriginalText;
		result.SourceLanguage = sourceLanguage;
		result.TargetLanguage = targetLanguage;
		result.CompletedAtMs = nowMs;

		RTT_InlineTranslateCallback callback = new RTT_InlineTranslateCallback(result, m_Cache, cacheKey, m_Config.CacheTtlMs, nowMs, m_Config.EnablePersistentTranslationCache, onDeliveryReady, recipientId, senderId, senderName, messageId);
		m_Provider.Translate(request, callback);
	}

	protected void BuildPendingTranslationWithDeliveryMulti(RTT_ChatEnvelope envelope, string sourceLanguage, string targetLanguage, int nowMs, string cacheKey, array<string> recipientIds, string senderId, string senderName, string messageId, RTT_AdminMultiLangReady onDeliveryReady)
	{
		Print(string.Format("[RTT] uid=%1 state=pending_async tgt=%2 recipients=%3", messageId, targetLanguage, recipientIds.Count().ToString()));

		string sourceToSend = TruncateForApi(envelope.OriginalText);
		RTT_TranslationRequest request = new RTT_TranslationRequest();
		request.MessageId = envelope.MessageId;
		request.SourceText = sourceToSend;
		request.SourceLanguage = sourceLanguage;
		request.TargetLanguage = targetLanguage;
		request.ContextTag = "chat";

		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = envelope.MessageId;
		result.OriginalText = envelope.OriginalText;
		result.SourceLanguage = sourceLanguage;
		result.TargetLanguage = targetLanguage;
		result.CompletedAtMs = nowMs;

		RTT_InlineTranslateCallbackMultiRecipient callback = new RTT_InlineTranslateCallbackMultiRecipient(result, m_Cache, cacheKey, m_Config.CacheTtlMs, nowMs, m_Config.EnablePersistentTranslationCache, onDeliveryReady, recipientIds, senderId, senderName, messageId);
		m_Provider.Translate(request, callback);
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
		string sourceToSend = TruncateForApi(envelope.OriginalText);
		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = envelope.MessageId;
		result.OriginalText = envelope.OriginalText;
		result.SourceLanguage = sourceLanguage;
		result.TargetLanguage = targetLanguage;
		result.CompletedAtMs = nowMs;

		RTT_TranslationRequest request = new RTT_TranslationRequest();
		request.MessageId = envelope.MessageId;
		request.SourceText = sourceToSend;
		request.SourceLanguage = sourceLanguage;
		request.TargetLanguage = targetLanguage;
		request.ContextTag = "chat";

		RTT_InlineTranslateCallback callback = new RTT_InlineTranslateCallback(result, m_Cache, cacheKey, m_Config.CacheTtlMs, nowMs, m_Config.EnablePersistentTranslationCache);
		m_Provider.Translate(request, callback);
		return result;
	}

	protected void DeliverOriginalOnlyToAll(RTT_ChatEnvelope envelope, int nowMs, out array<ref RTT_ClientDelivery> deliveries)
	{
		array<ref RTT_PlayerLanguagePreference> recipients;
		m_AudienceResolver.ResolveRecipients(envelope, m_Preferences, recipients);
		for (int i = 0; i < recipients.Count(); i++)
		{
			RTT_PlayerLanguagePreference pref = recipients[i];
			RTT_ClientDelivery delivery = new RTT_ClientDelivery();
			delivery.RecipientPlayerId = pref.OwnerPlayerId;
			delivery.Result = BuildOriginalOnly(envelope, pref.PreferredLanguage, nowMs);
			deliveries.Insert(delivery);
		}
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
		string policyName = RTT_ChannelResolver.GetChannelPolicyName(channel);
		if (policyName == "global")
			return m_Config.EnableChannelGlobal;
		if (policyName == "group")
			return m_Config.EnableChannelGroup;
		if (policyName == "faction")
			return m_Config.EnableChannelFaction;
		if (policyName == "vehicle")
			return m_Config.EnableChannelVehicle;
		if (policyName == "local")
			return m_Config.EnableChannelLocal;
		if (policyName == "direct")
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

		if (lower == "group")
		{
			m_Config.EnableChannelGroup = enabled;
			return;
		}

		if (lower == "faction")
		{
			m_Config.EnableChannelFaction = enabled;
			return;
		}

		if (lower == "vehicle")
		{
			m_Config.EnableChannelVehicle = enabled;
			return;
		}

		if (lower == "local")
		{
			m_Config.EnableChannelLocal = enabled;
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
		string s = "global=" + BoolText(m_Config.EnableChannelGlobal) + ", group=" + BoolText(m_Config.EnableChannelGroup) + ", faction=" + BoolText(m_Config.EnableChannelFaction);
		s = s + ", vehicle=" + BoolText(m_Config.EnableChannelVehicle) + ", local=" + BoolText(m_Config.EnableChannelLocal) + ", direct=" + BoolText(m_Config.EnableChannelDirect);
		return s;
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

class RTT_AdminMultiLangCallback : RTT_TranslationCallback
{
	protected ref RTT_AdminMultiLangAggregator m_Aggregator;
	protected string m_Lang;

	void RTT_AdminMultiLangCallback(RTT_AdminMultiLangAggregator aggregator, string lang)
	{
		m_Aggregator = aggregator;
		m_Lang = lang;
	}

	override void OnSuccess(RTT_TranslationResult result)
	{
		if (m_Aggregator)
			m_Aggregator.SetLang(m_Lang, result.TranslatedText, result.State == RTT_TRANSLATION_STATE_TRANSLATED);
	}

	override void OnFailure(string errorCode, string message)
	{
		if (m_Aggregator)
			m_Aggregator.SetLang(m_Lang, "", false);
	}
}

class RTT_AdminMultiLangAggregator
{
	protected ref RTT_Config m_Config;
	protected ref RTT_TranslationProvider m_Provider;
	protected ref RTT_AdminMultiLangReady m_Ready;
	protected ref RTT_TranslationResult m_Result;
	protected string m_Zh = "";
	protected string m_En = "";
	protected string m_Ru = "";
	protected int m_Count = 0;
	protected string m_RecipientId = "";
	protected string m_SenderId = "";
	protected string m_SenderName = "";
	protected string m_MessageId = "";

	void RTT_AdminMultiLangAggregator(RTT_Config config, RTT_TranslationProvider provider, RTT_AdminMultiLangReady ready)
	{
		m_Config = config;
		m_Provider = provider;
		m_Ready = ready;
		m_Result = new RTT_TranslationResult();
	}

	void Start(RTT_ChatEnvelope envelope, int nowMs)
	{
		m_Result.MessageId = envelope.MessageId;
		m_Result.OriginalText = envelope.OriginalText;
		m_Result.State = RTT_TRANSLATION_STATE_ORIGINAL;
		m_Result.CompletedAtMs = nowMs;
		m_RecipientId = envelope.SenderId;
		m_SenderId = envelope.SenderId;
		m_SenderName = envelope.SenderName;
		m_MessageId = envelope.MessageId;
		m_Zh = "";
		m_En = "";
		m_Ru = "";
		m_Count = 0;

		RequestLanguage(envelope, nowMs, "zh");
		RequestLanguage(envelope, nowMs, "en");
		RequestLanguage(envelope, nowMs, "ru");
	}

	protected void RequestLanguage(RTT_ChatEnvelope envelope, int nowMs, string targetLang)
	{
		RTT_TranslationRequest request = new RTT_TranslationRequest();
		request.MessageId = envelope.MessageId;
		request.SourceText = envelope.OriginalText;
		request.SourceLanguage = m_Config.DefaultSourceLanguage;
		request.TargetLanguage = targetLang;
		request.ContextTag = "chat";

		RTT_AdminMultiLangCallback callback = new RTT_AdminMultiLangCallback(this, targetLang);
		m_Provider.Translate(request, callback);
	}

	void SetLang(string lang, string text, bool success)
	{
		string value = text;
		if (!success)
			value = m_Result.OriginalText;

		if (lang == "zh")
			m_Zh = value;
		else if (lang == "en")
			m_En = value;
		else if (lang == "ru")
			m_Ru = value;

		m_Count = m_Count + 1;
		CheckComplete();
	}

	protected void CheckComplete()
	{
		if (m_Count != 3)
			return;

		m_Result.TranslatedText = "原文: " + m_Result.OriginalText + " | 中文: " + m_Zh + " | EN: " + m_En + " | RU: " + m_Ru;
		m_Result.State = RTT_TRANSLATION_STATE_TRANSLATED;

		if (m_Ready)
			m_Ready.OnReady(m_RecipientId, m_SenderId, m_SenderName, m_MessageId, m_Result);
	}
}

class RTT_InlineTranslateCallbackMultiRecipient : RTT_TranslationCallback
{
	protected ref RTT_TranslationResult m_Target;
	protected ref RTT_TranslationCache m_Cache;
	protected string m_CacheKey;
	protected int m_TtlMs;
	protected int m_NowMs;
	protected bool m_EnablePersistentCache;
	protected ref RTT_AdminMultiLangReady m_OnDeliveryReady;
	protected ref array<string> m_RecipientIds;
	protected string m_SenderId;
	protected string m_SenderName;
	protected string m_MessageId;

	void RTT_InlineTranslateCallbackMultiRecipient(RTT_TranslationResult target, RTT_TranslationCache cache, string cacheKey, int ttlMs, int nowMs, bool enablePersistentCache, RTT_AdminMultiLangReady onDeliveryReady, array<string> recipientIds, string senderId, string senderName, string messageId)
	{
		m_Target = target;
		m_Cache = cache;
		m_CacheKey = cacheKey;
		m_TtlMs = ttlMs;
		m_NowMs = nowMs;
		m_EnablePersistentCache = enablePersistentCache;
		m_OnDeliveryReady = onDeliveryReady;
		m_RecipientIds = recipientIds;
		m_SenderId = senderId;
		m_SenderName = senderName;
		m_MessageId = messageId;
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

		if (m_OnDeliveryReady && m_RecipientIds && m_MessageId != "")
		{
			string logText = m_Target.TranslatedText;
			if (logText.Length() > 80)
				logText = logText.Substring(0, 80) + "...";
			for (int i = 0; i < m_RecipientIds.Count(); i++)
			{
				string recipientId = m_RecipientIds[i];
				Print(string.Format("[RTT] uid=%1 state=delivery_ready recipient=%2 译文=\"%3\"", m_MessageId, recipientId, logText));
				m_OnDeliveryReady.OnReady(recipientId, m_SenderId, m_SenderName, m_MessageId, m_Target);
			}
		}
	}

	override void OnFailure(string errorCode, string message)
	{
		m_Target.TranslatedText = m_Target.OriginalText;
		m_Target.State = RTT_TRANSLATION_STATE_FAILED;
		m_Target.ErrorCode = errorCode;
		m_Target.ErrorMessage = message;

		if (m_OnDeliveryReady && m_RecipientIds && m_MessageId != "")
		{
			for (int i = 0; i < m_RecipientIds.Count(); i++)
			{
				string recipientId = m_RecipientIds[i];
				Print(string.Format("[RTT] uid=%1 state=delivery_failed recipient=%2 code=%3", m_MessageId, recipientId, errorCode));
				m_OnDeliveryReady.OnReady(recipientId, m_SenderId, m_SenderName, m_MessageId, m_Target);
			}
		}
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
	protected ref RTT_AdminMultiLangReady m_OnDeliveryReady;
	protected string m_RecipientId;
	protected string m_SenderId;
	protected string m_SenderName;
	protected string m_MessageId;

	void RTT_InlineTranslateCallback(RTT_TranslationResult target, RTT_TranslationCache cache, string cacheKey, int ttlMs, int nowMs, bool enablePersistentCache = false, RTT_AdminMultiLangReady onDeliveryReady = null, string recipientId = "", string senderId = "", string senderName = "", string messageId = "")
	{
		m_Target = target;
		m_Cache = cache;
		m_CacheKey = cacheKey;
		m_TtlMs = ttlMs;
		m_NowMs = nowMs;
		m_EnablePersistentCache = enablePersistentCache;
		m_OnDeliveryReady = onDeliveryReady;
		m_RecipientId = recipientId;
		m_SenderId = senderId;
		m_SenderName = senderName;
		m_MessageId = messageId;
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

		if (m_OnDeliveryReady && m_RecipientId != "" && m_MessageId != "")
		{
			string logText = m_Target.TranslatedText;
			if (logText.Length() > 80)
				logText = logText.Substring(0, 80) + "...";
			Print(string.Format("[RTT] uid=%1 state=delivery_ready recipient=%2 译文=\"%3\"", m_MessageId, m_RecipientId, logText));
			m_OnDeliveryReady.OnReady(m_RecipientId, m_SenderId, m_SenderName, m_MessageId, m_Target);
		}
	}

	override void OnFailure(string errorCode, string message)
	{
		m_Target.TranslatedText = m_Target.OriginalText;
		m_Target.State = RTT_TRANSLATION_STATE_FAILED;
		m_Target.ErrorCode = errorCode;
		m_Target.ErrorMessage = message;

		if (m_OnDeliveryReady && m_RecipientId != "" && m_MessageId != "")
		{
			Print(string.Format("[RTT] uid=%1 state=delivery_failed recipient=%2 code=%3", m_MessageId, m_RecipientId, errorCode));
			m_OnDeliveryReady.OnReady(m_RecipientId, m_SenderId, m_SenderName, m_MessageId, m_Target);
		}
	}
}
