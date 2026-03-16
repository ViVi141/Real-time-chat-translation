class RTT_CacheEntry
{
	string Key;
	ref RTT_TranslationResult Value;
	int ExpiresAtMs;
}

class RTT_TranslationCache
{
	protected static const string CACHE_PATH = "$profile:RTCT_CACHE.txt";

	protected ref array<ref RTT_CacheEntry> m_Entries;
	protected int m_Capacity;

	void RTT_TranslationCache(int capacity = 256)
	{
		m_Capacity = capacity;
		m_Entries = new array<ref RTT_CacheEntry>();
	}

	bool TryGet(string key, int nowMs, out RTT_TranslationResult value)
	{
		for (int i = 0; i < m_Entries.Count(); i++)
		{
			RTT_CacheEntry entry = m_Entries[i];
			if (entry.Key != key)
				continue;

			if (entry.ExpiresAtMs > 0 && entry.ExpiresAtMs <= nowMs)
			{
				m_Entries.RemoveOrdered(i);
				break;
			}

			value = entry.Value;
			return true;
		}

		value = null;
		return false;
	}

	void PruneExpired(int nowMs)
	{
		for (int i = m_Entries.Count() - 1; i >= 0; i--)
		{
			RTT_CacheEntry entry = m_Entries[i];
			if (entry.ExpiresAtMs > 0 && entry.ExpiresAtMs <= nowMs)
				m_Entries.RemoveOrdered(i);
		}
	}

	void Put(string key, RTT_TranslationResult value, int ttlMs, int nowMs)
	{
		if (m_Entries.Count() >= m_Capacity)
			PruneExpired(nowMs);

		for (int i = 0; i < m_Entries.Count(); i++)
		{
			if (m_Entries[i].Key != key)
				continue;

			m_Entries[i].Value = value;
			m_Entries[i].ExpiresAtMs = nowMs + ttlMs;
			return;
		}

		if (m_Entries.Count() >= m_Capacity)
		{
			m_Entries.RemoveOrdered(0);
		}

		RTT_CacheEntry entry = new RTT_CacheEntry();
		entry.Key = key;
		entry.Value = value;
		entry.ExpiresAtMs = nowMs + ttlMs;
		m_Entries.Insert(entry);
	}

	void LoadFromProfile()
	{
		m_Entries.Clear();

		if (!FileIO.FileExist(CACHE_PATH))
			return;

		FileHandle fh = FileIO.OpenFile(CACHE_PATH, FileMode.READ);
		if (!fh)
			return;

		string line;
		while (fh.ReadLine(line) >= 0)
		{
			RTT_CacheEntry parsed;
			if (!TryParseLine(line, parsed))
				continue;

			m_Entries.Insert(parsed);
			if (m_Entries.Count() > m_Capacity)
				m_Entries.RemoveOrdered(0);
		}

		fh.Close();
	}

	void SaveToProfile()
	{
		FileHandle fh = FileIO.OpenFile(CACHE_PATH, FileMode.WRITE);
		if (!fh)
			return;

		for (int i = 0; i < m_Entries.Count(); i++)
		{
			RTT_CacheEntry entry = m_Entries[i];
			if (!entry || !entry.Value)
				continue;

			fh.WriteLine(SerializeEntry(entry));
		}

		fh.Close();
	}

	void Clear(bool clearPersisted = false)
	{
		m_Entries.Clear();
		if (!clearPersisted)
			return;

		FileHandle fh = FileIO.OpenFile(CACHE_PATH, FileMode.WRITE);
		if (fh)
			fh.Close();
	}

	int Count()
	{
		return m_Entries.Count();
	}

	protected string SerializeEntry(RTT_CacheEntry entry)
	{
		RTT_TranslationResult value = entry.Value;
		string line = "";
		line = line + EscapeFlat(entry.Key) + "\t";
		line = line + EscapeFlat(value.MessageId) + "\t";
		line = line + EscapeFlat(value.OriginalText) + "\t";
		line = line + EscapeFlat(value.TranslatedText) + "\t";
		line = line + EscapeFlat(value.SourceLanguage) + "\t";
		line = line + EscapeFlat(value.TargetLanguage) + "\t";
		line = line + value.State.ToString() + "\t";
		line = line + EscapeFlat(value.ErrorCode) + "\t";
		line = line + EscapeFlat(value.ErrorMessage) + "\t";
		line = line + value.CompletedAtMs.ToString() + "\t";
		line = line + entry.ExpiresAtMs.ToString();
		return line;
	}

	protected bool TryParseLine(string line, out RTT_CacheEntry entry)
	{
		entry = null;
		array<string> parts = {};
		line.Split("\t", parts, false);
		if (parts.Count() < 11)
			return false;

		RTT_TranslationResult result = new RTT_TranslationResult();
		result.MessageId = UnescapeFlat(parts[1]);
		result.OriginalText = UnescapeFlat(parts[2]);
		result.TranslatedText = UnescapeFlat(parts[3]);
		result.SourceLanguage = UnescapeFlat(parts[4]);
		result.TargetLanguage = UnescapeFlat(parts[5]);
		result.State = parts[6].ToInt();
		result.ErrorCode = UnescapeFlat(parts[7]);
		result.ErrorMessage = UnescapeFlat(parts[8]);
		result.CompletedAtMs = parts[9].ToInt();

		entry = new RTT_CacheEntry();
		entry.Key = UnescapeFlat(parts[0]);
		entry.Value = result;
		entry.ExpiresAtMs = parts[10].ToInt();
		return true;
	}

	protected string EscapeFlat(string value)
	{
		string outStr = value;
		string bs = "\\";
		outStr.Replace(bs, bs + bs);
		outStr.Replace("\t", bs + "t");
		outStr.Replace("\n", bs + "n");
		outStr.Replace("\r", bs + "r");
		return outStr;
	}

	protected string UnescapeFlat(string value)
	{
		string outStr = value;
		string bs = "\\";
		outStr.Replace(bs + "t", "\t");
		outStr.Replace(bs + "n", "\n");
		outStr.Replace(bs + "r", "\r");
		outStr.Replace(bs + bs, bs);
		return outStr;
	}
}
