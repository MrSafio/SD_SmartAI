modded class eAIBase
{
	protected ref SD_SmartAIBrain m_SD_SmartBrain;

	SD_SmartAIBrain SD_GetBrain()
	{
		if (!m_SD_SmartBrain)
			m_SD_SmartBrain = new SD_SmartAIBrain(this);
		return m_SD_SmartBrain;
	}

	override void EEHitBy(TotalDamageResult damageResult, int damageType, EntityAI source, int component, string dmgZone, string ammo, vector modelPos, float speedCoef)
	{
		super.EEHitBy(damageResult, damageType, source, component, dmgZone, ammo, modelPos, speedCoef);

		SD_SmartAIBrain brain = SD_GetBrain();
		if (brain)
			brain.OnHitReaction(source, dmgZone, ammo);
	}

	override void EEKilled(Object killer)
	{
		SD_SmartAISquadBlackboard bb = SD_SmartAISquadBlackboard.GetForGroup(GetGroup());
		if (bb)
			bb.OnMemberKilled();

		super.EEKilled(killer);
	}
};
