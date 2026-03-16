//! Resolves which players can see a channel message. Only those players' languages are used
//! as translation targets, reducing unnecessary API calls for recipients who cannot see the channel.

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
		string policy = RTT_ChannelResolver.GetChannelPolicyName(envelope.Channel);

		if (policy == "direct")
		{
			if (candidatePlayerId == envelope.SenderId)
				return true;
			if (envelope.TargetPlayerId == "")
				return false;
			return candidatePlayerId == envelope.TargetPlayerId;
		}

		if (policy == "group" || policy == "faction")
		{
			int senderIdInt = envelope.SenderId.ToInt();
			int candidateIdInt = candidatePlayerId.ToInt();
			if (senderIdInt <= 0 || candidateIdInt <= 0)
				return true;
			if (!ArePlayersInSameFaction(senderIdInt, candidateIdInt))
				return false;
		}

		if (policy == "vehicle")
		{
			int senderIdInt = envelope.SenderId.ToInt();
			int candidateIdInt = candidatePlayerId.ToInt();
			if (senderIdInt <= 0 || candidateIdInt <= 0)
				return true;
			if (!ArePlayersInSameVehicle(senderIdInt, candidateIdInt))
				return false;
		}

		return true;
	}

	protected bool ArePlayersInSameFaction(int playerIdA, int playerIdB)
	{
		if (playerIdA == playerIdB)
			return true;

		Faction factionA = GetPlayerFaction(playerIdA);
		Faction factionB = GetPlayerFaction(playerIdB);

		if (!factionA || !factionB)
			return true;

		return factionA == factionB;
	}

	protected Faction GetPlayerFaction(int playerId)
	{
		ChimeraGame game = ChimeraGame.Cast(GetGame());
		if (!game)
			return null;

		PlayerManager playerManager = game.GetPlayerManager();
		if (!playerManager)
			return null;

		if (!playerManager.IsPlayerConnected(playerId))
			return null;

		IEntity controlled = playerManager.GetPlayerControlledEntity(playerId);
		if (!controlled)
			return null;

		FactionAffiliationComponent factionComp = FactionAffiliationComponent.Cast(controlled.FindComponent(FactionAffiliationComponent));
		if (!factionComp)
			return null;

		return factionComp.GetAffiliatedFaction();
	}

	protected bool ArePlayersInSameVehicle(int playerIdA, int playerIdB)
	{
		if (playerIdA == playerIdB)
			return true;

		IEntity entityA = GetPlayerControlledEntity(playerIdA);
		IEntity entityB = GetPlayerControlledEntity(playerIdB);
		if (!entityA || !entityB)
			return true;

		IEntity vehicleA = GetVehicleOfEntity(entityA);
		IEntity vehicleB = GetVehicleOfEntity(entityB);
		if (!vehicleA || !vehicleB)
			return true;

		return vehicleA == vehicleB;
	}

	protected IEntity GetPlayerControlledEntity(int playerId)
	{
		ChimeraGame game = ChimeraGame.Cast(GetGame());
		if (!game)
			return null;

		PlayerManager playerManager = game.GetPlayerManager();
		if (!playerManager || !playerManager.IsPlayerConnected(playerId))
			return null;

		return playerManager.GetPlayerControlledEntity(playerId);
	}

	protected IEntity GetVehicleOfEntity(IEntity entity)
	{
		if (!entity)
			return null;

		IEntity parent = entity.GetParent();
		if (!parent)
			return null;

		BaseCompartmentSlot slot = BaseCompartmentSlot.Cast(parent.FindComponent(BaseCompartmentSlot));
		if (!slot)
			return null;

		return slot.GetVehicle();
	}
}
