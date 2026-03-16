class RTT_PlayerPreferenceStore
{
	protected ref array<ref RTT_PlayerLanguagePreference> m_Items;

	void RTT_PlayerPreferenceStore()
	{
		m_Items = new array<ref RTT_PlayerLanguagePreference>();
	}

	void SetPreference(string playerId, string language, bool enabled = true, bool showOriginal = false)
	{
		RTT_PlayerLanguagePreference pref = GetByPlayerId(playerId);
		if (!pref)
		{
			pref = new RTT_PlayerLanguagePreference();
			pref.OwnerPlayerId = playerId;
			m_Items.Insert(pref);
		}

		pref.PreferredLanguage = language;
		pref.Enabled = enabled;
		pref.ShowOriginal = showOriginal;
	}

	void RemoveByPlayerId(string playerId)
	{
		for (int i = 0; i < m_Items.Count(); i++)
		{
			if (m_Items[i].OwnerPlayerId != playerId)
				continue;

			m_Items.RemoveOrdered(i);
			return;
		}
	}

	RTT_PlayerLanguagePreference GetByPlayerId(string playerId)
	{
		for (int i = 0; i < m_Items.Count(); i++)
		{
			if (m_Items[i].OwnerPlayerId == playerId)
				return m_Items[i];
		}

		return null;
	}

	array<ref RTT_PlayerLanguagePreference> GetAll()
	{
		return m_Items;
	}
}
