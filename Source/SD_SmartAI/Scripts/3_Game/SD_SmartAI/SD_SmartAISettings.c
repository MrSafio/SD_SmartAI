class SD_SmartAISettings
{
	static const string PROFILE_DIR = "$profile:SD_SmartAI";
	static const string CONFIG_PATH = "$profile:SD_SmartAI\\Settings.json";
	static const int CURRENT_VERSION = 4;

	protected static ref SD_SmartAISettings s_Instance;

	int m_Version = 0;
	int Enabled = 1;
	int EnableDebugLog = 0;

	//! Tactical evaluation cadence (seconds)
	float BrainUpdateIntervalSec = 0.85;

	//! 1. Ammo, Safe Weapon Scavenging & Emergency CQB Sidearm Swap
	int EnableAmmoScavenge = 1;
	float WeaponSearchRadius = 28.0;
	float LowAmmoMagRatio = 0.25;
	int EnableEmergencySidearmSwap = 1;

	//! 2. Squad Morale, Casualties (Dead + Unconscious) & Survival
	int EnableSquadMorale = 1;
	float SquadRetreatSurvivalRatio = 0.45;
	float SquadRetreatAmmoRatio = 0.35;
	float SquadCasualtyPanicRatio = 0.50;
	float CasualtyMemorySeconds = 120.0;
	float SoloRetreatHealthRatio = 0.42;
	float CriticalBloodRatio = 0.55;
	int CriticalBleedSources = 2;

	//! 3. Squad Tactics: Formations (opt-in), Roles, Safe Pincer, Sniper & Radio
	int EnableDynamicFormations = 0;
	int EnableSquadRoles = 1;
	int EnablePincerFlanking = 1;
	float PincerFlankAngleDeg = 52.0;
	float SniperOverwatchMinDist = 60.0;
	int SniperRepositionShots = 3;
	int EnableRadioSquadAlert = 1;
	float RadioAlertRadius = 110.0;

	//! 4. Suppression, Corner Peeking & Last-Known-Position (LKP)
	int EnableSuppressionSystem = 1;
	float SuppressionDecayPerSec = 0.22;
	float SuppressionPinThreshold = 0.75;
	int EnableCornerPeeking = 1;
	float LKP_MemorySeconds = 18.0;

	//! 5. Tactical Smoke, Frag Grenades & Live Explosive Dodge
	int EnableTacticalSmoke = 1;
	int MaxVirtualSmokesPerMilitaryAI = 1;
	float SmokeCooldownSec = 65.0;
	int EnableTacticalFrag = 1;
	float FragMinDist = 20.0;
	float FragMaxDist = 34.0;
	float FragCooldownSec = 55.0;
	int EnableGrenadeDodge = 1;
	float GrenadeDangerRadius = 14.0;

	//! 6. Local Terrain & Environment Awareness
	int EnableTerrainAwareness = 1;
	float UrbanScanRadius = 35.0;
	float TerrainScanIntervalSec = 4.5;
	int UrbanBuildingThreshold = 2;
	int ForestTreeThreshold = 5;
	float RetreatDistanceOpen = 45.0;
	float RetreatDistanceForest = 30.0;
	float RetreatDistanceUrban = 22.0;

	//! 7. Smart Combat, Stances (DayZ-tuned: Crouch-first, Sniper Prone >= 110m), Vehicle & Night
	int EnableSmartEvasion = 1;
	float EvadeChance = 0.55;
	float EvadeHitBonusChance = 0.80;
	int EvadeCooldownMs = 2600;
	float EvadeAimDotThreshold = 0.92;

	int EnableTacticalStrafing = 1;
	float StrafeMinDist = 5.0;
	float StrafeMaxDist = 22.0;

	int EnableSmartStances = 1;
	float CrouchCombatMinDist = 22.0;
	float ProneSniperMinDist = 110.0;
	float StanceChangeCooldownSec = 3.0;

	int EnableAntiVehicleDodge = 1;
	float VehicleDangerDist = 32.0;
	int EnableNightLightDiscipline = 1;
	int EnablePredatorKiting = 1;

	//! 8. Safe Bandaging, Tactical Reloading & Anti-Distraction
	int EnableSafeBandaging = 1;
	int EnableTacticalReloading = 1;
	int BlockCombatLooting = 1;

	//! 9. Faction / Role Specific Doctrines
	int GuardsHoldPost = 1;
	float GuardMaxFallbackDist = 14.0;
	float GuardReturnPostDist = 16.0;
	int CiviliansFleeThreat = 1;
	int MilitaryTacticalDiscipline = 1;
	int RaidersAggressionBoost = 1;

	//! 10. Personal Bodyguard Doctrine & Paid Quest Contracts
	int BodyguardProtectPlayer = 1;
	float BodyguardMaxLeashDist = 28.0;
	float BodyguardRetreatHealthRatio = 0.28;
	int BodyguardRadioCallouts = 1;
	float BodyguardCalloutCooldownSec = 10.0;
	int BodyguardAutoOverwatch = 1;

	string BodyguardCurrencyClass = "ExpansionBanknoteHryvnia";
	int BodyguardTacticalQuestID = 201;
	int BodyguardTacticalPrice = 25000;
	int BodyguardEliteQuestID = 202;
	int BodyguardElitePrice = 45000;

	static SD_SmartAISettings Get()
	{
		if (!s_Instance)
		{
			s_Instance = new SD_SmartAISettings();
			s_Instance.Load();
		}
		return s_Instance;
	}

	static void SD_Log(string msg)
	{
		SD_SmartAISettings cfg = Get();
		if (cfg && cfg.EnableDebugLog)
			Print("[SD_SmartAI][DEBUG] " + msg);
	}

	void Validate()
	{
		BrainUpdateIntervalSec = Math.Clamp(BrainUpdateIntervalSec, 0.4, 5.0);
		WeaponSearchRadius = Math.Clamp(WeaponSearchRadius, 5.0, 60.0);
		LowAmmoMagRatio = Math.Clamp(LowAmmoMagRatio, 0.05, 0.8);
		SquadRetreatSurvivalRatio = Math.Clamp(SquadRetreatSurvivalRatio, 0.1, 0.9);
		SquadRetreatAmmoRatio = Math.Clamp(SquadRetreatAmmoRatio, 0.1, 0.9);
		SquadCasualtyPanicRatio = Math.Clamp(SquadCasualtyPanicRatio, 0.2, 0.95);
		SoloRetreatHealthRatio = Math.Clamp(SoloRetreatHealthRatio, 0.1, 0.85);
		CriticalBloodRatio = Math.Clamp(CriticalBloodRatio, 0.15, 0.85);
		CriticalBleedSources = Math.Clamp(CriticalBleedSources, 1, 6);
		FragMinDist = Math.Clamp(FragMinDist, 18.0, 30.0);
		FragMaxDist = Math.Clamp(FragMaxDist, FragMinDist + 4.0, 45.0);
		GrenadeDangerRadius = Math.Clamp(GrenadeDangerRadius, 8.0, 22.0);
		UrbanScanRadius = Math.Clamp(UrbanScanRadius, 15.0, 60.0);
		TerrainScanIntervalSec = Math.Clamp(TerrainScanIntervalSec, 2.0, 15.0);
		EvadeChance = Math.Clamp(EvadeChance, 0.05, 0.95);
		EvadeHitBonusChance = Math.Clamp(EvadeHitBonusChance, 0.1, 0.95);
		EvadeCooldownMs = Math.Clamp(EvadeCooldownMs, 1000, 10000);
		EvadeAimDotThreshold = Math.Clamp(EvadeAimDotThreshold, 0.75, 0.99);
		ProneSniperMinDist = Math.Clamp(ProneSniperMinDist, 80.0, 250.0);
		StanceChangeCooldownSec = Math.Clamp(StanceChangeCooldownSec, 1.5, 10.0);
		BodyguardMaxLeashDist = Math.Clamp(BodyguardMaxLeashDist, 10.0, 80.0);
		if (BodyguardCurrencyClass == "")
			BodyguardCurrencyClass = "ExpansionBanknoteHryvnia";
	}

	void Load()
	{
		if (!FileExist(PROFILE_DIR))
			MakeDirectory(PROFILE_DIR);

		if (FileExist(CONFIG_PATH))
		{
			JsonFileLoader<SD_SmartAISettings>.JsonLoadFile(CONFIG_PATH, this);
			Validate();
			if (m_Version < CURRENT_VERSION)
			{
				m_Version = CURRENT_VERSION;
				Save();
			}
			Print("[SD_SmartAI] Loaded v4.0 Military Utility AI (Author: Mostafa Zayid) from " + CONFIG_PATH);
		}
		else
		{
			m_Version = CURRENT_VERSION;
			Validate();
			Save();
			Print("[SD_SmartAI] Created default v4.0 settings at " + CONFIG_PATH);
		}
	}

	void Save()
	{
		if (!FileExist(PROFILE_DIR))
			MakeDirectory(PROFILE_DIR);

		JsonFileLoader<SD_SmartAISettings>.JsonSaveFile(CONFIG_PATH, this);
	}
};
