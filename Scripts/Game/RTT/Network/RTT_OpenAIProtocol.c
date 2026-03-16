class RTT_OpenAIMessage
{
	string Role;
	string Content;
}

class RTT_OpenAIProtocol
{
	static string BuildPrompt(string sourceText, string sourceLanguage, string targetLanguage)
	{
		string prompt = "Translate the following multiplayer game chat message. Return only translated text. ";
		prompt = prompt + "Source language: " + sourceLanguage + ". ";
		prompt = prompt + "Target language: " + targetLanguage + ". ";
		prompt = prompt + "Text: " + sourceText;
		return prompt;
	}

	static string BuildChatCompletionsPayload(string model, string prompt)
	{
		string safePrompt = EscapeJson(prompt);
		string safeModel = EscapeJson(model);
		string payload = "{\"model\":\"" + safeModel + "\",\"messages\":[{\"role\":\"user\",\"content\":\"" + safePrompt + "\"}],\"temperature\":0}";
		return payload;
	}

	static string EscapeJson(string raw)
	{
		string outStr = raw;
		outStr.Replace("\"", "'");
		outStr.Replace("\n", " ");
		outStr.Replace("\r", " ");
		return outStr;
	}

	static bool TryExtractChatContent(string responseBody, out string translated)
	{
		translated = "";
		string marker = "\"content\":\"";
		int start = responseBody.IndexOf(marker);
		if (start < 0)
			return false;

		start = start + marker.Length();
		int end = -1;
		for (int i = start; i < responseBody.Length(); i++)
		{
			if (responseBody.Substring(i, 1) == "\"")
			{
				end = i;
				break;
			}
		}

		if (end <= start)
			return false;

		translated = responseBody.Substring(start, end - start);
		return true;
	}
}
