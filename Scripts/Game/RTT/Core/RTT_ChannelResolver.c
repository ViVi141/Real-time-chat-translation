//! Resolves engine channelId to policy name using game API (GetChannelName).
//! Policy names match the game: global, group, faction, vehicle, local, direct.

class RTT_ChannelResolver
{
	//! Returns "global", "group", "faction", "vehicle", "local", "direct", or "global" as fallback.
	static string GetChannelPolicyName(int channelId)
	{
		string gameName = GetGameChannelName(channelId);
		if (gameName == "")
			return FallbackPolicyName(channelId);

		string lower = gameName;
		lower.ToLower();

		if (lower.IndexOf("global") >= 0)
			return "global";
		if (lower.IndexOf("group") >= 0)
			return "group";
		if (lower.IndexOf("faction") >= 0 || lower.IndexOf("side") >= 0)
			return "faction";
		if (lower.IndexOf("vehicle") >= 0)
			return "vehicle";
		if (lower.IndexOf("local") >= 0)
			return "local";
		if (lower.IndexOf("direct") >= 0 || lower.IndexOf("whisper") >= 0 || lower.IndexOf("private") >= 0)
			return "direct";

		return "global";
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
			return "group";
		if (channelId == RTT_MESSAGE_CHANNEL_DIRECT)
			return "direct";
		return "global";
	}
}
