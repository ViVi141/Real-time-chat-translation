class RTT_Config
{
	static const string PROFILE_CONFIG_PATH = "$profile:RTCT.JSON";

	int RequestTimeoutMs = 15000;
	int MaxRetryCount = 1;
	int CacheCapacity = 512;
	int CacheTtlMs = 300000;
	int RateLimitWindowMs = 1000;
	int RateLimitMaxRequests = 8;
	string DefaultSourceLanguage = "auto";
	string DefaultTargetLanguage = "en";
	string OpenAIBaseUrl = "http://127.0.0.1:11434/v1";
	string OpenAIModel = "gpt-4o-mini";
	string OpenAIApiKey = "";
	bool UseProxyGateway = false;
	string ProxyTranslatePath = "/translate";
	bool SendAuthorizationHeader = true;
	int CircuitBreakerFailureThreshold = 5;
	int CircuitBreakerOpenRequestCount = 20;
	int MaxSourceLength = 500;
	bool EnableTranslation = true;
	int HeartbeatIntervalMs = 10000;
	bool EnableChannelGlobal = true;
	bool EnableChannelGroup = true;
	bool EnableChannelFaction = true;
	bool EnableChannelVehicle = true;
	bool EnableChannelLocal = true;
	bool EnableChannelDirect = true;
	bool EnablePersistentTranslationCache = true;
	bool EnableAutoReload = true;
	int ConfigReloadIntervalMs = 3000;
	string RTTAdminPlayerIds = "";
	string RTTAdminUids = "";

	bool IsPlayerInRTTAdminList(string playerId)
	{
		if (RTTAdminPlayerIds == "")
			return false;

		array<string> parts = {};
		RTTAdminPlayerIds.Split(",", parts, true);
		for (int i = 0; i < parts.Count(); i++)
		{
			string part = parts[i];
			part = part.Trim();
			if (part == playerId)
				return true;
		}

		return false;
	}

	bool IsUidInRTTAdminList(string uid)
	{
		if (RTTAdminUids == "" || uid == "")
			return false;

		array<string> parts = {};
		RTTAdminUids.Split(",", parts, true);
		for (int i = 0; i < parts.Count(); i++)
		{
			string part = parts[i];
			part = part.Trim();
			if (part == uid)
				return true;
		}

		return false;
	}

	void LoadFromProfile()
	{
		if (!Replication.IsServer())
			return;

		if (!FileIO.FileExist(PROFILE_CONFIG_PATH))
		{
			SaveToProfile();
			Print("[RTT] Config file created at: " + PROFILE_CONFIG_PATH);
			return;
		}

		array<string> lines = {};
		FileHandle fh = FileIO.OpenFile(PROFILE_CONFIG_PATH, FileMode.READ);
		if (!fh)
		{
			Print("[RTT] Failed to open config, using defaults: " + PROFILE_CONFIG_PATH);
			return;
		}

		string line;
		while (fh.ReadLine(line) >= 0)
			lines.Insert(line);

		fh.Close();

		string stringValue;
		int intValue;
		bool boolValue;

		if (TryGetInt(lines, "RequestTimeoutMs", intValue)) RequestTimeoutMs = intValue;
		if (TryGetInt(lines, "MaxRetryCount", intValue)) MaxRetryCount = intValue;
		if (TryGetInt(lines, "CacheCapacity", intValue)) CacheCapacity = intValue;
		if (TryGetInt(lines, "CacheTtlMs", intValue)) CacheTtlMs = intValue;
		if (TryGetInt(lines, "RateLimitWindowMs", intValue)) RateLimitWindowMs = intValue;
		if (TryGetInt(lines, "RateLimitMaxRequests", intValue)) RateLimitMaxRequests = intValue;

		if (TryGetString(lines, "DefaultSourceLanguage", stringValue)) DefaultSourceLanguage = stringValue;
		if (TryGetString(lines, "DefaultTargetLanguage", stringValue)) DefaultTargetLanguage = stringValue;
		if (TryGetString(lines, "OpenAIBaseUrl", stringValue)) OpenAIBaseUrl = stringValue;
		if (TryGetString(lines, "OpenAIModel", stringValue)) OpenAIModel = stringValue;
		if (TryGetString(lines, "OpenAIApiKey", stringValue)) OpenAIApiKey = stringValue;
		if (TryGetString(lines, "ProxyTranslatePath", stringValue)) ProxyTranslatePath = stringValue;

		if (TryGetBool(lines, "UseProxyGateway", boolValue)) UseProxyGateway = boolValue;
		if (TryGetBool(lines, "SendAuthorizationHeader", boolValue)) SendAuthorizationHeader = boolValue;
		if (TryGetInt(lines, "CircuitBreakerFailureThreshold", intValue)) CircuitBreakerFailureThreshold = intValue;
		if (TryGetInt(lines, "CircuitBreakerOpenRequestCount", intValue)) CircuitBreakerOpenRequestCount = intValue;
		if (TryGetInt(lines, "MaxSourceLength", intValue)) MaxSourceLength = intValue;
		if (TryGetBool(lines, "EnableTranslation", boolValue)) EnableTranslation = boolValue;
		if (TryGetInt(lines, "HeartbeatIntervalMs", intValue)) HeartbeatIntervalMs = intValue;
		if (TryGetBool(lines, "EnableChannelGlobal", boolValue)) EnableChannelGlobal = boolValue;
		if (TryGetBool(lines, "EnableChannelGroup", boolValue)) EnableChannelGroup = boolValue;
		if (TryGetBool(lines, "EnableChannelFaction", boolValue)) EnableChannelFaction = boolValue;
		if (TryGetBool(lines, "EnableChannelVehicle", boolValue)) EnableChannelVehicle = boolValue;
		if (TryGetBool(lines, "EnableChannelLocal", boolValue)) EnableChannelLocal = boolValue;
		if (TryGetBool(lines, "EnableChannelDirect", boolValue)) EnableChannelDirect = boolValue;
		if (TryGetBool(lines, "EnableChannelTeam", boolValue))
		{
			EnableChannelGroup = boolValue;
			EnableChannelFaction = boolValue;
		}
		if (TryGetBool(lines, "EnablePersistentTranslationCache", boolValue)) EnablePersistentTranslationCache = boolValue;
		if (TryGetBool(lines, "EnableAutoReload", boolValue)) EnableAutoReload = boolValue;
		if (TryGetInt(lines, "ConfigReloadIntervalMs", intValue)) ConfigReloadIntervalMs = intValue;
		if (TryGetString(lines, "RTTAdminPlayerIds", stringValue)) RTTAdminPlayerIds = stringValue;
		if (TryGetString(lines, "RTTAdminUids", stringValue)) RTTAdminUids = stringValue;

		Print("[RTT] Config loaded from: " + PROFILE_CONFIG_PATH);
	}

	void SaveToProfile()
	{
		if (!Replication.IsServer())
			return;

		array<string> outLines = {};
		outLines.Insert("{");
		outLines.Insert("  \"RequestTimeoutMs\": " + RequestTimeoutMs.ToString() + ",");
		outLines.Insert("  \"MaxRetryCount\": " + MaxRetryCount.ToString() + ",");
		outLines.Insert("  \"CacheCapacity\": " + CacheCapacity.ToString() + ",");
		outLines.Insert("  \"CacheTtlMs\": " + CacheTtlMs.ToString() + ",");
		outLines.Insert("  \"RateLimitWindowMs\": " + RateLimitWindowMs.ToString() + ",");
		outLines.Insert("  \"RateLimitMaxRequests\": " + RateLimitMaxRequests.ToString() + ",");
		outLines.Insert("  \"DefaultSourceLanguage\": \"" + DefaultSourceLanguage + "\",");
		outLines.Insert("  \"DefaultTargetLanguage\": \"" + DefaultTargetLanguage + "\",");
		outLines.Insert("  \"OpenAIBaseUrl\": \"" + OpenAIBaseUrl + "\",");
		outLines.Insert("  \"OpenAIModel\": \"" + OpenAIModel + "\",");
		outLines.Insert("  \"OpenAIApiKey\": \"" + OpenAIApiKey + "\",");
		outLines.Insert("  \"UseProxyGateway\": " + BoolToJson(UseProxyGateway) + ",");
		outLines.Insert("  \"ProxyTranslatePath\": \"" + ProxyTranslatePath + "\",");
		outLines.Insert("  \"SendAuthorizationHeader\": " + BoolToJson(SendAuthorizationHeader) + ",");
		outLines.Insert("  \"CircuitBreakerFailureThreshold\": " + CircuitBreakerFailureThreshold.ToString() + ",");
		outLines.Insert("  \"CircuitBreakerOpenRequestCount\": " + CircuitBreakerOpenRequestCount.ToString() + ",");
		outLines.Insert("  \"MaxSourceLength\": " + MaxSourceLength.ToString() + ",");
		outLines.Insert("  \"EnableTranslation\": " + BoolToJson(EnableTranslation) + ",");
		outLines.Insert("  \"HeartbeatIntervalMs\": " + HeartbeatIntervalMs.ToString() + ",");
		outLines.Insert("  \"EnableChannelGlobal\": " + BoolToJson(EnableChannelGlobal) + ",");
		outLines.Insert("  \"EnableChannelGroup\": " + BoolToJson(EnableChannelGroup) + ",");
		outLines.Insert("  \"EnableChannelFaction\": " + BoolToJson(EnableChannelFaction) + ",");
		outLines.Insert("  \"EnableChannelVehicle\": " + BoolToJson(EnableChannelVehicle) + ",");
		outLines.Insert("  \"EnableChannelLocal\": " + BoolToJson(EnableChannelLocal) + ",");
		outLines.Insert("  \"EnableChannelDirect\": " + BoolToJson(EnableChannelDirect) + ",");
		outLines.Insert("  \"EnablePersistentTranslationCache\": " + BoolToJson(EnablePersistentTranslationCache) + ",");
		outLines.Insert("  \"EnableAutoReload\": " + BoolToJson(EnableAutoReload) + ",");
		outLines.Insert("  \"ConfigReloadIntervalMs\": " + ConfigReloadIntervalMs.ToString() + ",");
		outLines.Insert("  \"RTTAdminPlayerIds\": \"" + RTTAdminPlayerIds + "\",");
		outLines.Insert("  \"RTTAdminUids\": \"" + RTTAdminUids + "\"");
		outLines.Insert("}");

		FileHandle fh = FileIO.OpenFile(PROFILE_CONFIG_PATH, FileMode.WRITE);
		if (!fh)
		{
			Print("[RTT] Failed to write config: " + PROFILE_CONFIG_PATH);
			return;
		}

		for (int i = 0; i < outLines.Count(); i++)
			fh.WriteLine(outLines[i]);

		fh.Close();
	}

	protected bool TryGetString(array<string> lines, string key, out string value)
	{
		value = "";
		string token = "\"" + key + "\":";
		for (int i = 0; i < lines.Count(); i++)
		{
			string compact = CompactLine(lines[i]);
			int idx = compact.IndexOf(token);
			if (idx < 0)
				continue;

			string rhs = compact.Substring(idx + token.Length(), compact.Length() - (idx + token.Length()));
			rhs.Replace(",", "");
			if (rhs.Length() >= 2 && rhs.Substring(0, 1) == "\"" && rhs.Substring(rhs.Length() - 1, 1) == "\"")
				rhs = rhs.Substring(1, rhs.Length() - 2);

			value = rhs;
			return true;
		}

		return false;
	}

	protected bool TryGetInt(array<string> lines, string key, out int value)
	{
		value = 0;
		string raw;
		if (!TryGetString(lines, key, raw))
			return false;

		value = raw.ToInt();
		return true;
	}

	protected bool TryGetBool(array<string> lines, string key, out bool value)
	{
		value = false;
		string raw;
		if (!TryGetString(lines, key, raw))
			return false;

		string lower = raw;
		lower.ToLower();
		value = (lower == "true" || lower == "1");
		return true;
	}

	int GetProfileHash()
	{
		string content;
		if (!ReadProfileContent(content))
			return -1;

		return HashString(content);
	}

	protected bool ReadProfileContent(out string content)
	{
		content = "";
		if (!FileIO.FileExist(PROFILE_CONFIG_PATH))
			return false;

		FileHandle fh = FileIO.OpenFile(PROFILE_CONFIG_PATH, FileMode.READ);
		if (!fh)
			return false;

		string line;
		while (fh.ReadLine(line) >= 0)
			content = content + line + "\n";

		fh.Close();
		return true;
	}

	protected int HashString(string value)
	{
		int hash = 2166136261;
		string charset = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789{}[]:,./_- ";
		for (int i = 0; i < value.Length(); i++)
		{
			string ch = value.Substring(i, 1);
			int code = charset.IndexOf(ch);
			if (code < 0)
				code = 97;

			hash = (hash ^ code) * 16777619;
		}

		return hash;
	}

	protected string CompactLine(string line)
	{
		string compact = line;
		compact.Replace(" ", "");
		compact.Replace("\t", "");
		return compact;
	}

	protected string BoolToJson(bool value)
	{
		if (value)
			return "true";

		return "false";
	}
}
