class RTT_TranslationCallback
{
	void OnSuccess(RTT_TranslationResult result)
	{
	}

	void OnFailure(string errorCode, string message)
	{
	}
}

class RTT_TranslationProvider
{
	void Translate(RTT_TranslationRequest request, RTT_TranslationCallback callback)
	{
		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = request.MessageId;
		result.OriginalText = request.SourceText;
		result.TranslatedText = request.SourceText;
		result.SourceLanguage = request.SourceLanguage;
		result.TargetLanguage = request.TargetLanguage;
		result.State = RTT_TRANSLATION_STATE_FAILED;
		result.ErrorCode = "NOT_IMPLEMENTED";
		result.ErrorMessage = "Provider call is not wired yet";
		callback.OnSuccess(result);
	}
}
