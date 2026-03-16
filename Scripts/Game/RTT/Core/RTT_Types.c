const int RTT_MESSAGE_CHANNEL_GLOBAL = 0;
const int RTT_MESSAGE_CHANNEL_TEAM = 1;
const int RTT_MESSAGE_CHANNEL_DIRECT = 2;

const int RTT_TRANSLATION_STATE_ORIGINAL = 0;
const int RTT_TRANSLATION_STATE_TRANSLATED = 1;
const int RTT_TRANSLATION_STATE_FAILED = 2;

class RTT_ChatEnvelope
{
	string MessageId;
	string SenderId;
	string SenderName;
	string OriginalText;
	int Channel;
	string TargetPlayerId;
	int TimestampMs;
}

class RTT_TranslationRequest
{
	string MessageId;
	string SourceText;
	string SourceLanguage;
	string TargetLanguage;
	string ContextTag;
}

class RTT_TranslationResult
{
	string MessageId;
	string OriginalText;
	string TranslatedText;
	string SourceLanguage;
	string TargetLanguage;
	int State;
	string ErrorCode;
	string ErrorMessage;
	int CompletedAtMs;
}

class RTT_PlayerLanguagePreference
{
	string OwnerPlayerId;
	string PreferredLanguage;
	bool Enabled;
	bool ShowOriginal;
}

class RTT_ClientDelivery
{
	string RecipientPlayerId;
	ref RTT_TranslationResult Result;
}

class RTT_AdminMultiLangReady
{
	void OnReady(string recipientId, string senderId, string senderName, string messageId, RTT_TranslationResult result)
	{
	}
}
