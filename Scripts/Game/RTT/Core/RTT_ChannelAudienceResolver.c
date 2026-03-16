class RTT_ChannelAudienceResolver
{
	void ResolveRecipients(RTT_ChatEnvelope envelope, RTT_PlayerPreferenceStore preferences, out array<ref RTT_PlayerLanguagePreference> recipients)
	{
		recipients = new array<ref RTT_PlayerLanguagePreference>();
		array<ref RTT_PlayerLanguagePreference> all = preferences.GetAll();

		for (int i = 0; i < all.Count(); i++)
		{
			RTT_PlayerLanguagePreference pref = all[i];
			if (!pref || !pref.Enabled)
				continue;

			if (!IsRecipientForChannel(envelope, pref.OwnerPlayerId))
				continue;

			recipients.Insert(pref);
		}
	}

	protected bool IsRecipientForChannel(RTT_ChatEnvelope envelope, string candidatePlayerId)
	{
		if (RTT_ChannelResolver.GetChannelPolicyName(envelope.Channel) != "direct")
			return true;

		if (candidatePlayerId == envelope.SenderId)
			return true;

		if (envelope.TargetPlayerId == "")
			return false;

		return candidatePlayerId == envelope.TargetPlayerId;
	}
}
