class RTT_ClientPresentation
{
	static string BuildDisplayLine(string senderName, RTT_TranslationResult result, bool showOriginal)
	{
		string bodyText = result.TranslatedText;
		if (showOriginal || result.State == RTT_TRANSLATION_STATE_ORIGINAL)
			bodyText = result.OriginalText;

		if (result.State == RTT_TRANSLATION_STATE_FAILED)
			bodyText = result.OriginalText + " [translation unavailable]";

		if (result.State == RTT_TRANSLATION_STATE_TRANSLATED && !showOriginal)
			return "[T] " + senderName + ": " + bodyText;

		return senderName + ": " + bodyText;
	}
}
