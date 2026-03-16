class RTT_WindowCounter
{
	int WindowStartMs;
	int Count;
}

class RTT_RateLimiter
{
	protected int m_WindowMs;
	protected int m_MaxRequests;
	protected ref array<ref RTT_WindowCounter> m_Counters;
	protected ref array<string> m_PlayerIds;

	void RTT_RateLimiter(int windowMs = 1000, int maxRequests = 8)
	{
		m_WindowMs = windowMs;
		m_MaxRequests = maxRequests;
		m_Counters = new array<ref RTT_WindowCounter>();
		m_PlayerIds = new array<string>();
	}

	bool Allow(string playerId, int nowMs)
	{
		int idx = m_PlayerIds.Find(playerId);
		if (idx < 0)
		{
			RTT_WindowCounter counter = new RTT_WindowCounter();
			counter.WindowStartMs = nowMs;
			counter.Count = 1;
			m_PlayerIds.Insert(playerId);
			m_Counters.Insert(counter);
			return true;
		}

		RTT_WindowCounter existing = m_Counters[idx];
		if (nowMs - existing.WindowStartMs >= m_WindowMs)
		{
			existing.WindowStartMs = nowMs;
			existing.Count = 1;
			return true;
		}

		if (existing.Count >= m_MaxRequests)
			return false;

		existing.Count = existing.Count + 1;
		return true;
	}
}
