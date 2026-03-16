class RTT_ClientPresentation
{
	// 仅返回正文，不拼接发送者名称；游戏在显示聊天时已自带发送人名称，避免重复显示。
	static string BuildDisplayLine(string senderName, RTT_TranslationResult result, bool showOriginal)
	{
		string bodyText = result.TranslatedText;
		if (showOriginal || result.State == RTT_TRANSLATION_STATE_ORIGINAL)
			bodyText = result.OriginalText;

		if (result.State == RTT_TRANSLATION_STATE_FAILED)
			bodyText = result.OriginalText + " [translation unavailable]";

		if (result.State == RTT_TRANSLATION_STATE_TRANSLATED && !showOriginal)
			return "[T] " + bodyText;

		return bodyText;
	}
}
