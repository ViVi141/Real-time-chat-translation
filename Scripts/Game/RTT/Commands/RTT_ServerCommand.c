// RTT Subcommand Args (mirrors Ban-style subcommand parsing)
enum RTT_ERttSubcommandArg
{
	RTSA_MISSING,
	RTSA_HELP,
	RTSA_STATUS,
	RTSA_STATS,
	RTSA_TRANSLATION,
	RTSA_RELOAD,
	RTSA_LANG,
	RTSA_CHANNEL,
	RTSA_CACHE,
	RTSA_END
}

// RTT Translation Args
enum RTT_ETranslationArgs
{
	RTTA_COMMAND = 0,
	RTTA_SUBCOMMAND,
	RTTA_ONOFF,
	RTTA_END
}

// RTT Lang Args
enum RTT_ELangArgs
{
	RTLA_COMMAND = 0,
	RTLA_SUBCOMMAND,
	RTLA_CODE,
	RTLA_END
}

// RTT Channel Args
enum RTT_EChannelArgs
{
	RTCHA_COMMAND = 0,
	RTCHA_SUBCOMMAND,
	RTCHA_CHANNEL,
	RTCHA_ONOFF,
	RTCHA_END
}

// RTT Cache Args
enum RTT_ECacheArgs
{
	RTCEA_COMMAND = 0,
	RTCEA_SUBCOMMAND,
	RTCEA_ACTION,
	RTCEA_END
}

class RTT_ServerCommand : ScrServerCommand
{
	protected RTT_ERttSubcommandArg m_eSubcommandArg;

	override string GetKeyword()
	{
		return "rtt";
	}

	override bool IsServerSide()
	{
		return true;
	}

	override int RequiredRCONPermission()
	{
		return ERCONPermissions.PERMISSIONS_ADMIN;
	}

	override int RequiredChatPermission()
	{
		return EPlayerRole.ADMINISTRATOR;
	}

	protected ref ScrServerCmdResult HandleCommand(array<string> argv, int playerId)
	{
		string issuerPlayerId = playerId.ToString();

		RTT_Module module = RTT_Module.GetInstance();
		if (!module)
			return new ScrServerCmdResult("[RTT] Module not available.", EServerCmdResultType.ERR);

		if (!module.IsPlayerAdmin(issuerPlayerId))
			return new ScrServerCmdResult("[RTT] Permission denied. Admin required.", EServerCmdResultType.ERR);

		string response = "";
		bool handled = module.HandleRuntimeCommandFromArgv(argv, issuerPlayerId, response);
		if (!handled)
			return new ScrServerCmdResult(string.Empty, EServerCmdResultType.ERR);

		return new ScrServerCmdResult(response, EServerCmdResultType.OK);
	}

	override ref ScrServerCmdResult OnChatServerExecution(array<string> argv, int playerId)
	{
		return HandleCommand(argv, playerId);
	}

	override ref ScrServerCmdResult OnChatClientExecution(array<string> argv, int playerId)
	{
		return new ScrServerCmdResult(string.Empty, EServerCmdResultType.OK);
	}

	override ref ScrServerCmdResult OnRCONExecution(array<string> argv)
	{
		return HandleCommand(argv, 0);
	}

	override ref ScrServerCmdResult OnUpdate()
	{
		return new ScrServerCmdResult(string.Empty, EServerCmdResultType.OK);
	}
}
