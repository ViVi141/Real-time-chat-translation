class RTT_TransportResponse
{
	bool Success;
	string TranslatedText;
	string ErrorCode;
	string ErrorMessage;
}

class RTT_HeartbeatCallback
{
	void OnHeartbeatDone(bool success)
	{
	}
}

class RTT_HttpSender
{
	void PostJsonAsync(string url, string apiKey, string payload, bool sendAuthHeader, RestCallback restCallback)
	{
		string baseUrl;
		string requestPath;
		SplitUrl(url, baseUrl, requestPath);

		RestApi api = GetGame().GetRestApi();
		if (!api)
			return;

		RestContext context = api.GetContext(baseUrl);
		if (!context)
			return;

		string headerDef = "Content-Type,application/json";
		if (sendAuthHeader && apiKey != "")
			headerDef = headerDef + ",Authorization,Bearer " + apiKey;

		context.SetHeaders(headerDef);
		context.POST(restCallback, requestPath, payload);
	}

	protected void SplitUrl(string fullUrl, out string baseUrl, out string requestPath)
	{
		baseUrl = fullUrl;
		requestPath = "/";

		int scheme = fullUrl.IndexOf("://");
		int scanStart = 0;
		if (scheme >= 0)
			scanStart = scheme + 3;

		for (int i = scanStart; i < fullUrl.Length(); i++)
		{
			if (fullUrl.Substring(i, 1) != "/")
				continue;

			baseUrl = fullUrl.Substring(0, i);
			requestPath = fullUrl.Substring(i, fullUrl.Length() - i);
			return;
		}
	}
}

class RTT_TransportRestHolder
{
	protected ref RTT_TranslationCallback m_Callback;
	protected ref RTT_TranslationRequest m_Request;
	protected ref RTT_TranslationTransport m_Transport;
	protected ref RestCallback m_RestCallback;

	void RTT_TransportRestHolder(RTT_TranslationCallback callback, RTT_TranslationRequest request, RTT_TranslationTransport transport)
	{
		m_Callback = callback;
		m_Request = request;
		m_Transport = transport;
	}

	void SetRestCallback(RestCallback restCallback)
	{
		m_RestCallback = restCallback;
	}

	void OnRestSuccess(RestCallback cb)
	{
		string uid = m_Request.MessageId;
		string responseBody = cb.GetData();
		string translated;
		bool parsed = responseBody != "" && RTT_OpenAIProtocol.TryExtractChatContent(responseBody, translated);
		bool plausible = parsed && RTT_OpenAIProtocol.IsPlausibleTranslation(m_Request.SourceText, translated);

		if (parsed && !plausible)
			Print(string.Format("[RTT] uid=%1 state=output_rejected (injection?)", uid));

		if (plausible)
		{
			string logText = translated;
			if (logText.Length() > 80)
				logText = logText.Substring(0, 80) + "...";
			Print(string.Format("[RTT] uid=%1 state=translated line=\"%2\"", uid, logText));
			RTT_TranslationResult result = new RTT_TranslationResult();
			result.MessageId = m_Request.MessageId;
			result.OriginalText = m_Request.SourceText;
			result.TranslatedText = translated;
			result.SourceLanguage = m_Request.SourceLanguage;
			result.TargetLanguage = m_Request.TargetLanguage;
			result.State = RTT_TRANSLATION_STATE_TRANSLATED;
			result.CompletedAtMs = 0;
			if (m_Callback)
				m_Callback.OnSuccess(result);
		}
		else
		{
			if (!parsed)
				Print(string.Format("[RTT] uid=%1 state=parse_failed bodyLen=%2", uid, responseBody.Length()));
			RTT_TranslationResult result = new RTT_TranslationResult();
			result.MessageId = m_Request.MessageId;
			result.OriginalText = m_Request.SourceText;
			result.TranslatedText = m_Request.SourceText;
			result.SourceLanguage = m_Request.SourceLanguage;
			result.TargetLanguage = m_Request.TargetLanguage;
			result.State = RTT_TRANSLATION_STATE_FAILED;
			result.ErrorCode = "OPENAI_PARSE_FAILED";
			if (parsed && !plausible)
				result.ErrorCode = "OUTPUT_REJECTED";
			result.ErrorMessage = responseBody;
			result.CompletedAtMs = 0;
			if (m_Callback)
				m_Callback.OnSuccess(result);
		}

		if (m_Transport)
			m_Transport.RemovePendingHolder(this);
	}

	void OnRestError(RestCallback cb)
	{
		string code = "HTTP_ERROR";
		string data = cb.GetData();
		if (cb.GetRestResult() == ERestResult.EREST_ERROR_TIMEOUT)
			code = "TIMEOUT";

		string msgPreview = data;
		if (msgPreview.Length() > 200)
			msgPreview = msgPreview.Substring(0, 200) + "...";
		Print(string.Format("[RTT] uid=%1 state=failed code=%2 msg=%3", m_Request.MessageId, code, msgPreview));

		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = m_Request.MessageId;
		result.OriginalText = m_Request.SourceText;
		result.TranslatedText = m_Request.SourceText;
		result.SourceLanguage = m_Request.SourceLanguage;
		result.TargetLanguage = m_Request.TargetLanguage;
		result.State = RTT_TRANSLATION_STATE_FAILED;
		result.ErrorCode = code;
		result.ErrorMessage = data;
		result.CompletedAtMs = 0;
		if (m_Callback)
			m_Callback.OnSuccess(result);

		if (m_Transport)
			m_Transport.RemovePendingHolder(this);
	}
}

class RTT_HeartbeatRestHolder
{
	protected ref RTT_HeartbeatCallback m_Callback;

	void RTT_HeartbeatRestHolder(RTT_HeartbeatCallback callback)
	{
		m_Callback = callback;
	}

	void OnRestSuccess(RestCallback cb)
	{
		if (m_Callback)
			m_Callback.OnHeartbeatDone(true);
	}

	void OnRestError(RestCallback cb)
	{
		if (m_Callback)
			m_Callback.OnHeartbeatDone(false);
	}
}

class RTT_TranslationTransport
{
	protected ref RTT_HttpSender m_HttpSender;
	protected ref array<ref RTT_TransportRestHolder> m_PendingHolders;
	protected static const int RTT_PENDING_MAX = 32;

	void RTT_TranslationTransport(RTT_HttpSender httpSender = null)
	{
		if (httpSender)
			m_HttpSender = httpSender;
		else
			m_HttpSender = new RTT_HttpSender();

		m_PendingHolders = new array<ref RTT_TransportRestHolder>();
	}

	void RemovePendingHolder(RTT_TransportRestHolder holder)
	{
		if (!m_PendingHolders)
			return;

		int idx = m_PendingHolders.Find(holder);
		if (idx >= 0)
			m_PendingHolders.RemoveOrdered(idx);
	}

	void TranslateWithOpenAI(string baseUrl, string apiKey, string model, string payload, int timeoutMs, RTT_TranslationRequest request, RTT_TranslationCallback callback, bool useProxyGateway = false, string proxyTranslatePath = "/translate", bool sendAuthHeader = true)
	{
		string url = BuildEndpoint(baseUrl, useProxyGateway, proxyTranslatePath);

		if (!m_PendingHolders)
			m_PendingHolders = new array<ref RTT_TransportRestHolder>();

		if (m_PendingHolders.Count() >= RTT_PENDING_MAX)
			m_PendingHolders.RemoveOrdered(0);

		Print(string.Format("[RTT] uid=%1 state=http_post", request.MessageId));

		RTT_TransportRestHolder holder = new RTT_TransportRestHolder(callback, request, this);
		m_PendingHolders.Insert(holder);

		RestCallback restCallback = new RestCallback();
		holder.SetRestCallback(restCallback);
		restCallback.SetOnSuccess(holder.OnRestSuccess);
		restCallback.SetOnError(holder.OnRestError);

		m_HttpSender.PostJsonAsync(url, apiKey, payload, sendAuthHeader, restCallback);
	}

	protected string BuildEndpoint(string baseUrl, bool useProxyGateway, string proxyTranslatePath)
	{
		string endpoint = baseUrl;
		if (endpoint.Length() > 0 && endpoint.Substring(endpoint.Length() - 1, 1) == "/")
			endpoint = endpoint.Substring(0, endpoint.Length() - 1);

		if (useProxyGateway)
		{
			string proxyPath = proxyTranslatePath;
			if (proxyPath == "")
				proxyPath = "/translate";

			if (proxyPath.Substring(0, 1) != "/")
				proxyPath = "/" + proxyPath;

			return endpoint + proxyPath;
		}

		return endpoint + "/chat/completions";
	}

	void RunHeartbeat(RTT_Config config, RTT_HeartbeatCallback callback)
	{
		if (!config || !callback)
			return;

		string prompt = RTT_OpenAIProtocol.BuildPrompt("ok", "en", "en");
		string payload = RTT_OpenAIProtocol.BuildChatCompletionsPayload(config.OpenAIModel, prompt);
		string url = BuildEndpoint(config.OpenAIBaseUrl, config.UseProxyGateway, config.ProxyTranslatePath);

		RTT_HeartbeatRestHolder holder = new RTT_HeartbeatRestHolder(callback);
		RestCallback restCallback = new RestCallback();
		restCallback.SetOnSuccess(holder.OnRestSuccess);
		restCallback.SetOnError(holder.OnRestError);

		m_HttpSender.PostJsonAsync(url, config.OpenAIApiKey, payload, config.SendAuthorizationHeader, restCallback);
	}
}
