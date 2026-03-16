//! Resolves engine channelId to policy name using game API (GetChannelName) so channel
//! identification matches the game instead of hardcoded 0/1/2.

class RTT_ChannelResolver
{
	//! Returns "global", "team", "direct", or "unknown" for use in config/IsChannelEnabled.
	static string GetChannelPolicyName(int channelId)
	{
		string gameName = GetGameChannelName(channelId);
		if (gameName == "")
			return FallbackPolicyName(channelId);

		string lower = gameName;
		lower.ToLower();

		if (lower.IndexOf("global") >= 0)
			return "global";
		if (lower.IndexOf("team") >= 0 || lower.IndexOf("side") >= 0 || lower.IndexOf("group") >= 0)
			return "team";
		if (lower.IndexOf("direct") >= 0 || lower.IndexOf("whisper") >= 0 || lower.IndexOf("private") >= 0)
			return "direct";

		return "unknown";
	}

	//! Returns a display name for logging (game name or fallback).
	static string GetChannelDisplayName(int channelId)
	{
		string gameName = GetGameChannelName(channelId);
		if (gameName != "")
			return gameName + "(" + channelId.ToString() + ")";

		string fallback = FallbackPolicyName(channelId);
		return fallback + "(" + channelId.ToString() + ")";
	}

	protected static string GetGameChannelName(int channelId)
	{
		BaseChatEntity chat = BaseChatEntity.Cast(GetGame().GetChat());
		if (!chat)
			return "";

		return chat.GetChannelName(channelId);
	}

	protected static string FallbackPolicyName(int channelId)
	{
		if (channelId == RTT_MESSAGE_CHANNEL_GLOBAL)
			return "global";
		if (channelId == RTT_MESSAGE_CHANNEL_TEAM)
			return "team";
		if (channelId == RTT_MESSAGE_CHANNEL_DIRECT)
			return "direct";
		return "unknown";
	}
}
