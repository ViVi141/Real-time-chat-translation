class RTT_TransportResponse
{
	bool Success;
	string TranslatedText;
	string ErrorCode;
	string ErrorMessage;
}

class RTT_HttpSender
{
	bool PostJson(string url, string apiKey, string payload, int timeoutMs, bool sendAuthHeader, out string responseBody, out int statusCode, out string errorText)
	{
		responseBody = "";
		statusCode = 0;
		errorText = "";

		string baseUrl;
		string requestPath;
		SplitUrl(url, baseUrl, requestPath);

		RestApi api = GetGame().GetRestApi();
		if (!api)
		{
			errorText = "RestApi unavailable";
			return false;
		}

		RestContext context = api.GetContext(baseUrl);
		if (!context)
		{
			errorText = "RestContext unavailable for " + baseUrl;
			return false;
		}

		string headers = "Content-Type: application/json";
		if (sendAuthHeader && apiKey != "")
			headers = headers + "\nAuthorization: Bearer " + apiKey;

		context.SetHeaders(headers);
		responseBody = context.POST_now(requestPath, payload);

		if (responseBody == "")
		{
			statusCode = 0;
			errorText = "Empty response";
			return false;
		}

		statusCode = 200;
		return true;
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

class RTT_TranslationTransport
{
	protected ref RTT_HttpSender m_HttpSender;

	void RTT_TranslationTransport(RTT_HttpSender httpSender = null)
	{
		if (httpSender)
			m_HttpSender = httpSender;
		else
			m_HttpSender = new RTT_HttpSender();
	}

	void TranslateWithOpenAI(string baseUrl, string apiKey, string model, string payload, int timeoutMs, RTT_TransportResponse response, bool useProxyGateway = false, string proxyTranslatePath = "/translate", bool sendAuthHeader = true)
	{
		string url = BuildEndpoint(baseUrl, useProxyGateway, proxyTranslatePath);
		string responseBody;
		int statusCode;
		string errorText;

		bool ok = m_HttpSender.PostJson(url, apiKey, payload, timeoutMs, sendAuthHeader, responseBody, statusCode, errorText);
		if (!ok)
		{
			response.Success = false;
			response.TranslatedText = "";
			response.ErrorCode = "HTTP_SEND_FAILED";
			response.ErrorMessage = errorText;
			return;
		}

		if (statusCode < 200 || statusCode >= 300)
		{
			response.Success = false;
			response.TranslatedText = "";
			response.ErrorCode = "HTTP_STATUS_" + statusCode.ToString();
			response.ErrorMessage = responseBody;
			return;
		}

		string translated;
		if (!RTT_OpenAIProtocol.TryExtractChatContent(responseBody, translated))
		{
			response.Success = false;
			response.TranslatedText = "";
			response.ErrorCode = "OPENAI_PARSE_FAILED";
			response.ErrorMessage = responseBody;
			return;
		}

		response.Success = true;
		response.TranslatedText = translated;
		response.ErrorCode = "";
		response.ErrorMessage = "";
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
}
