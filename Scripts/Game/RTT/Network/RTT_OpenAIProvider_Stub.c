class RTT_OpenAIProviderCallbackWrapper : RTT_TranslationCallback
{
	protected ref RTT_OpenAIProvider_Stub m_Provider;
	protected ref RTT_TranslationCallback m_Inner;
	protected ref RTT_TranslationRequest m_Request;
	protected int m_RetryCount;

	void RTT_OpenAIProviderCallbackWrapper(RTT_OpenAIProvider_Stub provider, RTT_TranslationCallback inner, RTT_TranslationRequest request, int retryCount = 0)
	{
		m_Provider = provider;
		m_Inner = inner;
		m_Request = request;
		m_RetryCount = retryCount;
	}

	override void OnSuccess(RTT_TranslationResult result)
	{
		if (m_Provider)
			m_Provider.NotifyTranslationComplete(result);
		if (m_Inner)
			m_Inner.OnSuccess(result);
	}

	override void OnFailure(string errorCode, string message)
	{
		if (m_Provider && m_Request && m_Provider.ShouldRetry(errorCode, m_RetryCount))
		{
			Print(string.Format("[RTT] uid=%1 state=retry attempt=%2 code=%3", m_Request.MessageId, (m_RetryCount + 1).ToString(), errorCode));
			m_Provider.RetryTranslate(m_Request, m_Inner, m_RetryCount + 1);
			return;
		}

		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = m_Request.MessageId;
		result.OriginalText = m_Request.SourceText;
		result.TranslatedText = m_Request.SourceText;
		result.SourceLanguage = m_Request.SourceLanguage;
		result.TargetLanguage = m_Request.TargetLanguage;
		result.State = RTT_TRANSLATION_STATE_FAILED;
		result.ErrorCode = errorCode;
		result.ErrorMessage = message;
		result.CompletedAtMs = 0;

		if (m_Provider)
			m_Provider.NotifyTranslationComplete(result);
		if (m_Inner)
			m_Inner.OnSuccess(result);
	}
}

class RTT_OpenAIProvider_Stub : RTT_TranslationProvider
{
	protected static int s_ConsecutiveFailures;
	protected static int s_CircuitOpenRemaining;

	static void ResetCircuitBreaker()
	{
		s_ConsecutiveFailures = 0;
		s_CircuitOpenRemaining = 0;
	}

	protected ref RTT_Config m_Config;
	protected ref RTT_TranslationTransport m_Transport;

	void RTT_OpenAIProvider_Stub(RTT_Config config, RTT_TranslationTransport transport = null)
	{
		m_Config = config;
		if (transport)
			m_Transport = transport;
		else
			m_Transport = new RTT_TranslationTransport();
	}

	override void Translate(RTT_TranslationRequest request, RTT_TranslationCallback callback)
	{
		if (s_CircuitOpenRemaining > 0)
		{
			s_CircuitOpenRemaining = s_CircuitOpenRemaining - 1;
			Print(string.Format("[RTT] uid=%1 state=circuit_open", request.MessageId));
			RTT_TranslationResult blocked = new RTT_TranslationResult();
			blocked.MessageId = request.MessageId;
			blocked.OriginalText = request.SourceText;
			blocked.TranslatedText = request.SourceText;
			blocked.SourceLanguage = request.SourceLanguage;
			blocked.TargetLanguage = request.TargetLanguage;
			blocked.State = RTT_TRANSLATION_STATE_FAILED;
			blocked.ErrorCode = "CIRCUIT_OPEN";
			blocked.ErrorMessage = "Translation provider temporarily paused";
			blocked.CompletedAtMs = 0;
			callback.OnSuccess(blocked);
			return;
		}

		string prompt = RTT_OpenAIProtocol.BuildPrompt(request.SourceText, request.SourceLanguage, request.TargetLanguage);
		string payload = RTT_OpenAIProtocol.BuildChatCompletionsPayload(m_Config.OpenAIModel, prompt);

		Print(string.Format("[RTT] uid=%1 state=requesting provider", request.MessageId));

		RTT_OpenAIProviderCallbackWrapper wrapper = new RTT_OpenAIProviderCallbackWrapper(this, callback, request, 0);
		m_Transport.TranslateWithOpenAI(
			m_Config.OpenAIBaseUrl,
			m_Config.OpenAIApiKey,
			m_Config.OpenAIModel,
			payload,
			m_Config.RequestTimeoutMs,
			request,
			wrapper,
			m_Config.UseProxyGateway,
			m_Config.ProxyTranslatePath,
			m_Config.SendAuthorizationHeader
		);
	}

	int GetMaxRetryCount()
	{
		if (!m_Config)
			return 0;
		return m_Config.MaxRetryCount;
	}

	bool ShouldRetry(string errorCode, int retryCount)
	{
		return IsRetryableError(errorCode) && retryCount < GetMaxRetryCount();
	}

	void RetryTranslate(RTT_TranslationRequest request, RTT_TranslationCallback callback, int retryCount)
	{
		if (!request || !callback)
			return;

		string prompt = RTT_OpenAIProtocol.BuildPrompt(request.SourceText, request.SourceLanguage, request.TargetLanguage);
		string payload = RTT_OpenAIProtocol.BuildChatCompletionsPayload(m_Config.OpenAIModel, prompt);

		RTT_OpenAIProviderCallbackWrapper wrapper = new RTT_OpenAIProviderCallbackWrapper(this, callback, request, retryCount);
		m_Transport.TranslateWithOpenAI(
			m_Config.OpenAIBaseUrl,
			m_Config.OpenAIApiKey,
			m_Config.OpenAIModel,
			payload,
			m_Config.RequestTimeoutMs,
			request,
			wrapper,
			m_Config.UseProxyGateway,
			m_Config.ProxyTranslatePath,
			m_Config.SendAuthorizationHeader
		);
	}

	void NotifyTranslationComplete(RTT_TranslationResult result)
	{
		if (result.State == RTT_TRANSLATION_STATE_TRANSLATED)
			s_ConsecutiveFailures = 0;
		else
		{
			s_ConsecutiveFailures = s_ConsecutiveFailures + 1;
			if (s_ConsecutiveFailures >= m_Config.CircuitBreakerFailureThreshold)
			{
				s_CircuitOpenRemaining = m_Config.CircuitBreakerOpenRequestCount;
				s_ConsecutiveFailures = 0;
			}
		}
	}

	protected bool IsRetryableError(string errorCode)
	{
		if (errorCode == "HTTP_SEND_FAILED")
			return true;

		if (errorCode == "TIMEOUT")
			return true;

		if (errorCode.IndexOf("HTTP_STATUS_5") == 0)
			return true;

		if (errorCode == "HTTP_STATUS_429")
			return true;

		return false;
	}
}
