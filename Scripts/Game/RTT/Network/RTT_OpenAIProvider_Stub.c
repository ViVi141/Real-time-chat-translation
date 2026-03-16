class RTT_OpenAIProvider_Stub : RTT_TranslationProvider
{
	protected static int s_ConsecutiveFailures;
	protected static int s_CircuitOpenRemaining;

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

		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = request.MessageId;
		result.OriginalText = request.SourceText;
		result.SourceLanguage = request.SourceLanguage;
		result.TargetLanguage = request.TargetLanguage;
		result.CompletedAtMs = 0;

		int attempts = m_Config.MaxRetryCount + 1;
		string lastCode = "TRANSPORT_NOT_WIRED";
		string lastMessage = "No attempts executed";

		for (int i = 0; i < attempts; i++)
		{
			RTT_TransportResponse response = new RTT_TransportResponse();
			m_Transport.TranslateWithOpenAI(
				m_Config.OpenAIBaseUrl,
				m_Config.OpenAIApiKey,
				m_Config.OpenAIModel,
				payload,
				m_Config.RequestTimeoutMs,
				response,
				m_Config.UseProxyGateway,
				m_Config.ProxyTranslatePath,
				m_Config.SendAuthorizationHeader
			);

			if (response.Success)
			{
				s_ConsecutiveFailures = 0;
				result.TranslatedText = response.TranslatedText;
				result.State = RTT_TRANSLATION_STATE_TRANSLATED;
				result.ErrorCode = "";
				result.ErrorMessage = "";
				callback.OnSuccess(result);
				return;
			}

			lastCode = response.ErrorCode;
			lastMessage = response.ErrorMessage;

			if (!IsRetryableError(lastCode))
				break;
		}

		s_ConsecutiveFailures = s_ConsecutiveFailures + 1;
		if (s_ConsecutiveFailures >= m_Config.CircuitBreakerFailureThreshold)
		{
			s_CircuitOpenRemaining = m_Config.CircuitBreakerOpenRequestCount;
			s_ConsecutiveFailures = 0;
		}

		result.TranslatedText = request.SourceText;
		result.State = RTT_TRANSLATION_STATE_FAILED;
		result.ErrorCode = lastCode;
		result.ErrorMessage = lastMessage + " | payload=" + payload;

		callback.OnSuccess(result);
	}

	protected bool IsRetryableError(string errorCode)
	{
		if (errorCode == "HTTP_SEND_FAILED")
			return true;

		if (errorCode.IndexOf("HTTP_STATUS_5") == 0)
			return true;

		if (errorCode == "HTTP_STATUS_429")
			return true;

		return false;
	}
}
