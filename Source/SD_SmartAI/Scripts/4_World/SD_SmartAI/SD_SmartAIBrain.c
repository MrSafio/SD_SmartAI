enum SD_AIRole
{
	GENERAL = 0,
	MILITARY = 1,
	GUARD = 2,
	CIVILIAN = 3,
	RAIDER = 4,
	BODYGUARD = 5
};

enum SD_SquadCombatRole
{
	RIFLEMAN = 0,
	SNIPER_OVERWATCH = 1,
	FLANKER_LEFT = 2,
	FLANKER_RIGHT = 3,
	SUPPRESSOR = 4
};

enum SD_TerrainType
{
	OPEN_FIELD = 0,
	FOREST = 1,
	URBAN = 2
};

enum SD_TacticalMode
{
	NORMAL = 0,
	SCAVENGE_WEAPON = 1,
	RETREAT_COVER = 2,
	HIDE_CONCEAL = 3,
	FLEE_CIVILIAN = 4,
	GUARD_DEFEND = 5,
	PINCER_FLANK = 6,
	OVERWATCH_HOLD = 7,
	PINNED_SUPPRESSED = 8,
	DODGE_VEHICLE = 9,
	KITE_PREDATOR = 10,
	SUPPRESS_COVER = 11,
	DODGE_EXPLOSIVE = 12
};

class SD_SmartAIBrain
{
	eAIBase m_Unit;

	SD_AIRole m_Role = SD_AIRole.GENERAL;
	SD_SquadCombatRole m_CombatRole = SD_SquadCombatRole.RIFLEMAN;
	SD_TerrainType m_Terrain = SD_TerrainType.OPEN_FIELD;
	SD_TacticalMode m_Mode = SD_TacticalMode.NORMAL;

	//! Staggered Timers & Human Reaction Variance
	float m_LastEvalTime = 0.0;
	float m_LastForcedEvalTime = -10.0;
	float m_ReactionDelay = 0.5;
	float m_ModeLockUntil = 0.0;
	float m_NextStanceChangeTime = 0.0;

	//! Local Terrain Fallback Cache (used when unit is > 18m from squad scanner)
	float m_LastLocalTerrainScan = -999.0;
	Object m_LocalBestBuilding = null;
	Object m_LocalBestTree = null;

	//! Burst-Strafe Rhythm
	float m_NextStrafeSwitchTime = 0.0;
	float m_StrafeAngle = 0.0;
	bool m_StrafePauseToAim = false;

	//! Suppression & Hit Tracking
	float m_SuppressionLevel = 0.0;
	float m_LastSuppressionUpdate = 0.0;

	//! Last Known Enemy Position (LKP) & Sniper Shot Counter
	vector m_LastKnownEnemyPos = vector.Zero;
	float m_LastSeenEnemyTime = -999.0;
	float m_EnemyHiddenSinceTime = 0.0;
	int m_ActiveEnemyCount = 0;
	int m_SniperShotsAtPos = 0;

	//! Ammo, Weapon Scavenging & Per-Unit Supply Limits
	bool m_HasLoadedFirearm = true;
	bool m_IsLowAmmo = false;
	Weapon_Base m_ScavengeWeapon = null;
	float m_LastFailedWeaponScan = -999.0;
	float m_LastFailedSmokeScan = -999.0;
	float m_LastFailedFragScan = -999.0;
	int m_VirtualSmokesLeft = 1;

	//! Squad Morale Ratios (includes Dead + Unconscious!)
	int m_SquadAlive = 1;
	float m_SquadSurvivalRatio = 1.0;
	float m_SquadAmmoRatio = 1.0;
	float m_SquadCasualtyRatio = 0.0;

	//! Anchored Tactical Waypoints & Hazard Dodging
	vector m_RetreatPos = vector.Zero;
	float m_RetreatUntil = 0.0;
	vector m_FlankPos = vector.Zero;
	float m_FlankUntil = 0.0;
	vector m_HomePostPos = vector.Zero;
	vector m_VehicleDodgePos = vector.Zero;
	vector m_ExplosiveDodgePos = vector.Zero;
	float m_LastHazardCheckTime = -999.0;

	//! Bodyguard Radio Callouts & Overwatch Timer
	float m_LastBodyguardCalloutTime = -999.0;
	string m_LastCalloutTag = "";
	float m_LastOverwatchCheckTime = -999.0;

	void SD_SmartAIBrain(eAIBase unit)
	{
		m_Unit = unit;
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		float now = GetGame().GetTickTime();
		m_LastEvalTime = now - Math.RandomFloat(0.0, cfg.BrainUpdateIntervalSec);
		m_LastSuppressionUpdate = now;
		m_ReactionDelay = Math.RandomFloat(0.35, 0.90);
		m_VirtualSmokesLeft = cfg.MaxVirtualSmokesPerMilitaryAI;

		if (unit)
			m_HomePostPos = unit.GetPosition();
	}

	bool IsEnabled()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		return cfg && cfg.Enabled == 1 && m_Unit && m_Unit.IsAlive();
	}

	SD_SmartAISquadBlackboard GetBlackboard()
	{
		return SD_SmartAISquadBlackboard.GetForGroup(m_Unit.GetGroup());
	}

	PlayerBase GetBodyguardOwner()
	{
		eAIGroup g = m_Unit.GetGroup();
		if (!g)
			return null;
		DayZPlayerImplement leader = g.GetLeader();
		if (leader && leader != m_Unit && !leader.IsAI() && leader.IsAlive())
			return PlayerBase.Cast(leader);
		return null;
	}

	bool IsCriticallyWounded(float hpOverride = -1.0)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		float hpThresh = cfg.SoloRetreatHealthRatio;
		if (hpOverride > 0.0)
			hpThresh = hpOverride;

		if (m_Unit.GetHealth01("", "") < hpThresh)
			return true;
		if (m_Unit.GetHealth01("", "Blood") < cfg.CriticalBloodRatio)
			return true;
		if (m_Unit.GetBleedingSourceCount() >= cfg.CriticalBleedSources)
			return true;

		return false;
	}

	//! Instant hit reaction from eAIBase.EEHitBy (Friendly-fire safe)
	void OnHitReaction(EntityAI source, string dmgZone, string ammo)
	{
		if (!IsEnabled())
			return;

		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		float now = GetGame().GetTickTime();

		if (source)
		{
			EntityAI rootAttacker = source;
			Man rootMan = source.GetHierarchyRootPlayer();
			if (rootMan)
				rootAttacker = rootMan;

			DayZPlayerImplement ap = DayZPlayerImplement.Cast(rootAttacker);
			if (ap && !m_Unit.PlayerIsEnemy(ap))
				return;
		}

		if (cfg.EnableSuppressionSystem)
		{
			float dt = Math.Clamp(now - m_LastSuppressionUpdate, 0.0, 5.0);
			m_SuppressionLevel = Math.Max(0.0, m_SuppressionLevel - (cfg.SuppressionDecayPerSec * dt));
			m_SuppressionLevel = Math.Min(m_SuppressionLevel + 0.50, 1.0);
			m_LastSuppressionUpdate = now;
		}

		SD_SmartAISquadBlackboard bb = GetBlackboard();
		if (bb && source)
			bb.BroadcastRadioAlert(m_Unit, source);

		if (m_Role == SD_AIRole.BODYGUARD)
			SendBodyguardCallout("HIT", "Taking fire! Engaging and moving to cover!");

		if ((now - m_LastForcedEvalTime) >= 0.3)
		{
			m_LastForcedEvalTime = now;
			m_LastEvalTime = -10.0;
		}
	}

	//! Unified Fast Hazard Scanner: Live Unpinned Frag Grenades + Incoming Speeding Vehicles!
	bool CheckImmediateHazards()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !IsEnabled() || m_Unit.IsInTransport())
		{
			m_VehicleDodgePos = vector.Zero;
			m_ExplosiveDodgePos = vector.Zero;
			return false;
		}

		if (!cfg.EnableAntiVehicleDodge && !cfg.EnableGrenadeDodge)
			return false;

		float now = GetGame().GetTickTime();
		if ((now - m_LastHazardCheckTime) < 0.45)
			return (m_ExplosiveDodgePos != vector.Zero || m_VehicleDodgePos != vector.Zero);

		m_LastHazardCheckTime = now;
		m_VehicleDodgePos = vector.Zero;
		m_ExplosiveDodgePos = vector.Zero;

		vector myPos = m_Unit.GetPosition();
		float scanRadius = Math.Max(cfg.VehicleDangerDist, cfg.GrenadeDangerRadius);
		array<Object> objects = new array<Object>();
		GetGame().GetObjectsAtPosition(myPos, scanRadius, objects, null);

		float grenRadSq = cfg.GrenadeDangerRadius * cfg.GrenadeDangerRadius;

		for (int i = 0; i < objects.Count(); i++)
		{
			Object obj = objects[i];
			if (!obj || obj == m_Unit)
				continue;

			//! 1. LIVE UNPINNED EXPLOSIVE GRENADE! (Highest survival priority!)
			if (cfg.EnableGrenadeDodge && m_ExplosiveDodgePos == vector.Zero)
			{
				Grenade_Base g = Grenade_Base.Cast(obj);
				if (g && !g.IsPinned() && !g.IsInherited(SmokeGrenadeBase) && !g.IsDamageDestroyed())
				{
					vector gPos = g.GetPosition();
					if (vector.DistanceSq(myPos, gPos) <= grenRadSq)
					{
						vector awayG = vector.Direction(gPos, myPos);
						awayG[1] = 0;
						if (awayG.LengthSq() < 0.01)
							awayG = m_Unit.GetDirection() * -1.0;
						else
							awayG.Normalize();

						m_ExplosiveDodgePos = SnapToSafeGround(myPos + (awayG * 16.0), myPos);
						if (m_Role == SD_AIRole.BODYGUARD)
							SendBodyguardCallout("GRENADE", "GRENADE! Move back!");
						return true;
					}
				}
			}

			//! 2. INCOMING SPEEDING VEHICLE
			if (cfg.EnableAntiVehicleDodge && m_VehicleDodgePos == vector.Zero)
			{
				Transport veh = Transport.Cast(obj);
				if (veh)
				{
					vector vehVel = GetVelocity(veh);
					vehVel[1] = 0;
					if (vehVel.LengthSq() >= 16.0)
					{
						vector vToMe = vector.Direction(veh.GetPosition(), myPos);
						vToMe[1] = 0;
						float vDist = vToMe.Length();
						if (vDist >= 1.5 && vDist <= cfg.VehicleDangerDist)
						{
							vToMe.Normalize();
							vector vDir = vehVel.Normalized();
							if (vector.Dot(vDir, vToMe) >= 0.72)
							{
								float crossY = (vDir[0] * vToMe[2]) - (vDir[2] * vToMe[0]);
								vector perp = Vector(-vDir[2], 0, vDir[0]);
								if (crossY < 0.0)
									perp = perp * -1.0;
								m_VehicleDodgePos = SnapToSafeGround(myPos + (perp * 9.0), myPos);
							}
						}
					}
				}
			}
		}

		return (m_ExplosiveDodgePos != vector.Zero || m_VehicleDodgePos != vector.Zero);
	}

	void Evaluate(bool force = false)
	{
		if (!IsEnabled())
			return;

		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		float now = GetGame().GetTickTime();
		if (!force && (now - m_LastEvalTime) < cfg.BrainUpdateIntervalSec)
			return;

		float dt = Math.Clamp(now - m_LastSuppressionUpdate, 0.0, 5.0);
		m_LastSuppressionUpdate = now;
		if (m_SuppressionLevel > 0.0)
			m_SuppressionLevel = Math.Max(0.0, m_SuppressionLevel - (cfg.SuppressionDecayPerSec * dt));

		m_LastEvalTime = now;

		if (m_HomePostPos == vector.Zero)
			m_HomePostPos = m_Unit.GetPosition();

		//! 0. Check Immediate Hazards (Live Grenades & Speeding Vehicles)
		CheckImmediateHazards();

		//! 1. Identify Faction Role & Squad Combat Specialization
		EvaluateRole();
		EvaluateSquadCombatRole();

		//! 2. Weapon & Ammo State
		EvaluateAmmo();

		//! 3. Squad Morale, Dead + Unconscious Ratio & Ammo Ratio
		EvaluateSquad();

		//! 4. Targets, Outnumbered Count & Shared LKP
		eAITarget target = m_Unit.GetTarget();
		float threat = m_Unit.GetThreatToSelf();
		bool underThreat = (threat >= 0.35);
		bool targetIsEnemy = (target && !target.IsItem() && !target.IsNoise() && !target.IsDoor());
		vector threatPos = vector.Zero;

		SD_SmartAISquadBlackboard bb = GetBlackboard();
		CountActiveEnemies();

		if (target && targetIsEnemy)
		{
			threatPos = target.GetPosition(false);
			if (target.m_LOS)
			{
				m_LastKnownEnemyPos = threatPos;
				m_LastSeenEnemyTime = now;
				m_EnemyHiddenSinceTime = 0.0;
				if (bb)
					bb.UpdateSharedLKP(threatPos);

				if (m_Role == SD_AIRole.BODYGUARD && target.GetThreat() >= 0.4 && (target.IsPlayer() || target.IsVehicle()))
				{
					EntityAI tgtEnt = target.GetEntity();
					if (tgtEnt && m_Unit.PlayerIsEnemy(tgtEnt))
					{
						int distMeters = Math.Round(target.GetDistance());
						string bearing = SD_SmartAISquadBlackboard.GetCompassBearing(m_Unit.GetPosition(), threatPos);
						SendBodyguardCallout("CONTACT", "Contact! Hostile " + distMeters.ToString() + "m " + bearing + "!");
					}
				}
			}
			else if (m_EnemyHiddenSinceTime == 0.0 && m_LastKnownEnemyPos != vector.Zero)
			{
				m_EnemyHiddenSinceTime = now;
			}
		}
		else
		{
			if ((now - m_LastSeenEnemyTime) > cfg.LKP_MemorySeconds)
			{
				m_LastKnownEnemyPos = vector.Zero;
				m_EnemyHiddenSinceTime = 0.0;
			}
			else if (m_LastKnownEnemyPos == vector.Zero && bb)
			{
				m_LastKnownEnemyPos = bb.GetValidSharedLKP();
			}
		}

		//! 5. Proximity-Scoped Local Terrain Awareness (fixes cross-squad Urban/Open mismatch!)
		if (cfg.EnableTerrainAwareness && (underThreat || targetIsEnemy || m_LastKnownEnemyPos != vector.Zero))
		{
			Object bestBld = null;
			Object bestTree = null;
			vector myPos = m_Unit.GetPosition();

			if (bb && bb.CanReuseTerrainCache(myPos))
			{
				m_Terrain = bb.m_CachedTerrain;
				bestBld = bb.m_BestBuilding;
				bestTree = bb.m_BestTreeCover;
			}
			else if ((now - m_LastLocalTerrainScan) >= cfg.TerrainScanIntervalSec)
			{
				m_LastLocalTerrainScan = now;
				m_Terrain = SD_SmartAISquadBlackboard.ScanLocalTerrain(myPos, threatPos, bestBld, bestTree);
				m_LocalBestBuilding = bestBld;
				m_LocalBestTree = bestTree;
				if (bb)
					bb.StoreTerrainCache(myPos, m_Terrain, bestBld, bestTree);
			}
			else
			{
				bestBld = m_LocalBestBuilding;
				bestTree = m_LocalBestTree;
			}

			UpdateAnchoredWaypoints(cfg, now, threatPos, bestBld, bestTree);
		}
		else
		{
			m_FlankPos = vector.Zero;
			if (now > m_RetreatUntil)
				m_RetreatPos = vector.Zero;
		}

		//! 6. Optional Dynamic Squad Formation
		eAIGroup group = m_Unit.GetGroup();
		if (bb && group && group.GetFormationLeader() == m_Unit)
			bb.UpdateDynamicFormation(m_Role, m_Terrain, (underThreat || group.IsInCombat()));

		//! 7. Safe Non-Suicidal Weapon Scavenge
		if (cfg.EnableAmmoScavenge && !m_HasLoadedFirearm && (underThreat || targetIsEnemy) && m_Role != SD_AIRole.CIVILIAN)
		{
			if (!m_ScavengeWeapon || m_ScavengeWeapon.IsDamageDestroyed() || m_ScavengeWeapon.GetHierarchyParent())
			{
				m_ScavengeWeapon = null;
				if ((now - m_LastFailedWeaponScan) >= 5.0)
					FindSafeLoadedWeapon(cfg.WeaponSearchRadius, threatPos, now);
			}
		}
		else
		{
			m_ScavengeWeapon = null;
		}

		//! 8. Frag Flush ONLY during the realistic 3.5s - 8.5s window while enemy is still behind that cover!
		if (bb && cfg.EnableTacticalFrag && target && targetIsEnemy && !target.m_LOS && target.IsPlayer() && m_EnemyHiddenSinceTime > 0.0 && m_LastKnownEnemyPos != vector.Zero)
		{
			float hiddenDur = now - m_EnemyHiddenSinceTime;
			if (hiddenDur >= (3.5 + m_ReactionDelay) && hiddenDur <= 8.5)
				bb.TryThrowTacticalFrag(m_Unit, m_LastKnownEnemyPos, m_Role, m_LastFailedFragScan);
		}

		//! 9. Decide Tactical Mode (Utility AI + Military Doctrine)
		DecideTacticalMode(cfg, bb, now, threat, target, targetIsEnemy, threatPos);

		//! 10. Real Light-Level Night Discipline
		if (cfg.EnableNightLightDiscipline && (m_Mode == SD_TacticalMode.HIDE_CONCEAL || m_Mode == SD_TacticalMode.RETREAT_COVER || m_Mode == SD_TacticalMode.FLEE_CIVILIAN))
			EnforceNightStealth();
	}

	protected void EvaluateRole()
	{
		eAIGroup group = m_Unit.GetGroup();
		if (!group)
		{
			m_Role = SD_AIRole.GENERAL;
			return;
		}

		DayZPlayerImplement leader = group.GetLeader();
		if (leader && leader != m_Unit && !leader.IsAI())
		{
			m_Role = SD_AIRole.BODYGUARD;
			return;
		}

		eAIFaction faction = group.GetFaction();
		if (!faction)
		{
			m_Role = SD_AIRole.GENERAL;
			return;
		}

		if (faction.IsGuard())
		{
			m_Role = SD_AIRole.GUARD;
			return;
		}

		if (faction.IsPassive() || faction.IsObserver())
		{
			m_Role = SD_AIRole.CIVILIAN;
			return;
		}

		string fname = faction.GetName();
		fname.ToLower();

		if (fname.Contains("civilian") || fname.Contains("passive") || fname.Contains("observer"))
			m_Role = SD_AIRole.CIVILIAN;
		else if (fname.Contains("guard"))
			m_Role = SD_AIRole.GUARD;
		else if (fname.Contains("west") || fname.Contains("east") || fname.Contains("merc"))
			m_Role = SD_AIRole.MILITARY;
		else if (fname.Contains("raider") || fname.Contains("brawler") || fname.Contains("lunatic") || fname.Contains("shaman") || fname.Contains("yeet"))
			m_Role = SD_AIRole.RAIDER;
		else
			m_Role = SD_AIRole.GENERAL;
	}

	protected void EvaluateSquadCombatRole()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg.EnableSquadRoles)
		{
			m_CombatRole = SD_SquadCombatRole.RIFLEMAN;
			return;
		}

		Weapon_Base gun = Weapon_Base.Cast(m_Unit.GetItemInHands());
		if (gun && gun.m_Expansion_WeaponInfo)
		{
			bool isFullAuto = gun.m_Expansion_WeaponInfo.m_FireModes.Contains(ExpansionFireMode.FullAuto);
			ItemOptics optic = ItemOptics.Cast(gun.GetAttachedOptics());
			if (!isFullAuto && optic && optic.GetZeroingDistanceZoomMax() >= 800)
			{
				m_CombatRole = SD_SquadCombatRole.SNIPER_OVERWATCH;
				return;
			}
		}

		eAIGroup group = m_Unit.GetGroup();
		if (!group || group.Count() < 2)
		{
			m_CombatRole = SD_SquadCombatRole.RIFLEMAN;
			return;
		}

		int idx = group.GetIndex(m_Unit);
		if (idx == 0)
			m_CombatRole = SD_SquadCombatRole.SUPPRESSOR;
		else if ((idx % 2) == 1)
			m_CombatRole = SD_SquadCombatRole.FLANKER_LEFT;
		else
			m_CombatRole = SD_SquadCombatRole.FLANKER_RIGHT;
	}

	protected void CountActiveEnemies()
	{
		m_ActiveEnemyCount = 0;
		int tCount = m_Unit.TargetCount();
		for (int i = 0; i < tCount; i++)
		{
			eAITarget t = m_Unit.GetTarget(i);
			if (t && (t.IsPlayer() || t.IsVehicle()) && t.GetThreat() >= 0.3)
				m_ActiveEnemyCount++;
		}
	}

	protected void EvaluateAmmo()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		m_HasLoadedFirearm = (m_Unit.eAI_GetAnyWeaponToUse(true) != null);
		m_IsLowAmmo = !m_HasLoadedFirearm;

		if (m_HasLoadedFirearm)
		{
			Weapon_Base gun = Weapon_Base.Cast(m_Unit.GetItemInHands());
			if (gun && !gun.IsDamageDestroyed())
			{
				int mi = gun.GetCurrentMuzzle();
				Magazine mag = gun.GetMagazine(mi);
				if (mag && mag.GetAmmoMax() > 0)
				{
					float ratio = (float)mag.GetAmmoCount() / (float)mag.GetAmmoMax();
					Magazine reserve;
					bool hasReserve = m_Unit.eAI_HasAmmoForFirearm(gun, reserve);
					if (ratio <= cfg.LowAmmoMagRatio && !hasReserve)
						m_IsLowAmmo = true;
				}
			}
		}
	}

	protected void EvaluateSquad()
	{
		eAIGroup group = m_Unit.GetGroup();
		SD_SmartAISquadBlackboard bb = GetBlackboard();
		int recentDead = 0;
		if (bb)
			recentDead = bb.GetRecentCasualties();

		if (!group || group.Count() <= 1)
		{
			m_SquadAlive = 1;
			m_SquadSurvivalRatio = m_Unit.GetHealth01("", "");
			m_SquadCasualtyRatio = (float)recentDead / (float)(1 + recentDead);
			if (m_HasLoadedFirearm)
				m_SquadAmmoRatio = 1.0;
			else
				m_SquadAmmoRatio = 0.0;
			return;
		}

		int total = group.Count();
		int alive = 0;
		int conscious = 0;
		int healthy = 0;
		int armed = 0;

		for (int i = 0; i < total; i++)
		{
			DayZPlayerImplement member = group.GetMember(i);
			if (!member || !member.IsAlive())
				continue;

			alive++;
			if (member.IsUnconscious())
				continue;

			conscious++;
			SD_SmartAISettings cfg = SD_SmartAISettings.Get();
			PlayerBase pbMember = PlayerBase.Cast(member);
			int memberBleeds = 0;
			if (pbMember)
				memberBleeds = pbMember.GetBleedingSourceCount();

			if (member.GetHealth01("", "") >= cfg.SoloRetreatHealthRatio && member.GetHealth01("", "Blood") >= cfg.CriticalBloodRatio && memberBleeds < cfg.CriticalBleedSources)
				healthy++;

			eAIBase aiMember = eAIBase.Cast(member);
			if (aiMember)
			{
				if (aiMember.eAI_GetAnyWeaponToUse(true) != null)
					armed++;
			}
			else if (pbMember && pbMember.GetItemInHands() && pbMember.GetItemInHands().IsWeapon())
			{
				armed++;
			}
		}

		m_SquadAlive = Math.Max(conscious, 1);
		int originalSize = Math.Max(alive + recentDead, 1);
		int downedOrDead = recentDead + (alive - conscious);
		m_SquadSurvivalRatio = (float)healthy / (float)originalSize;
		m_SquadCasualtyRatio = (float)downedOrDead / (float)originalSize;
		m_SquadAmmoRatio = (float)armed / (float)m_SquadAlive;
	}

	protected void UpdateAnchoredWaypoints(SD_SmartAISettings cfg, float now, vector threatPos, Object bestBld, Object bestTree)
	{
		vector myPos = m_Unit.GetPosition();
		vector awayDir = vector.Zero;
		if (threatPos != vector.Zero)
		{
			awayDir = vector.Direction(threatPos, myPos);
			awayDir[1] = 0;
			if (awayDir.LengthSq() > 0.01)
				awayDir.Normalize();
		}

		bool retreating = (m_Mode == SD_TacticalMode.RETREAT_COVER || m_Mode == SD_TacticalMode.HIDE_CONCEAL || m_Mode == SD_TacticalMode.FLEE_CIVILIAN);
		if (!retreating || m_RetreatPos == vector.Zero || now > m_RetreatUntil)
		{
			m_RetreatPos = ComputeSafeRetreatPosition(cfg, myPos, awayDir, bestBld, bestTree);
			m_RetreatUntil = now + 12.0;
		}

		if (cfg.EnablePincerFlanking && m_Terrain != SD_TerrainType.OPEN_FIELD && threatPos != vector.Zero && (m_CombatRole == SD_SquadCombatRole.FLANKER_LEFT || m_CombatRole == SD_SquadCombatRole.FLANKER_RIGHT))
		{
			bool reachedFlank = (m_FlankPos != vector.Zero && vector.DistanceSq(myPos, m_FlankPos) <= 16.0);
			if (m_FlankPos == vector.Zero || reachedFlank || now > m_FlankUntil)
			{
				m_FlankPos = ComputeSafePincerFlankPosition(cfg, myPos, threatPos);
				m_FlankUntil = now + 10.0;
			}
		}
		else
		{
			m_FlankPos = vector.Zero;
		}
	}

	//! Raycast-verified flank point so flanker doesn't slam into a solid compound wall!
	protected vector ComputeSafePincerFlankPosition(SD_SmartAISettings cfg, vector myPos, vector threatPos)
	{
		vector toEnemy = vector.Direction(myPos, threatPos);
		toEnemy[1] = 0;
		float dist = toEnemy.Length();
		if (dist < 12.0 || dist > 130.0)
			return vector.Zero;

		toEnemy.Normalize();
		float angleRad = cfg.PincerFlankAngleDeg * Math.DEG2RAD;
		if (m_CombatRole == SD_SquadCombatRole.FLANKER_RIGHT)
			angleRad = -angleRad;

		float cosA = Math.Cos(angleRad);
		float sinA = Math.Sin(angleRad);
		vector rotDir = Vector(toEnemy[0] * cosA - toEnemy[2] * sinA, 0, toEnemy[0] * sinA + toEnemy[2] * cosA);
		rotDir.Normalize();

		float flankDist = Math.Clamp(dist * 0.60, 15.0, 36.0);
		vector candidate = SnapToSafeGround(myPos + (rotDir * flankDist), myPos);
		if (candidate == myPos)
			return vector.Zero;

		//! Check if a solid wall blocks the direct path within 8m
		vector hitPos, hitNormal;
		int hitComp;
		set<Object> results = new set<Object>();
		if (DayZPhysics.RaycastRV(myPos + Vector(0, 1.1, 0), candidate + Vector(0, 1.1, 0), hitPos, hitNormal, hitComp, results, null, m_Unit, false, false, ObjIntersectView, 0.3))
		{
			if (vector.DistanceSq(myPos, hitPos) < 64.0)
				return vector.Zero;
		}

		return candidate;
	}

	//! FIXED: Urban cover targets the EXTERIOR sheltered side of the building (NOT the interior center wall!)
	protected vector ComputeSafeRetreatPosition(SD_SmartAISettings cfg, vector myPos, vector awayDir, Object bestBuilding, Object bestTreeCover)
	{
		if (awayDir == vector.Zero)
		{
			awayDir = m_Unit.GetDirection() * -1.0;
			awayDir[1] = 0;
			if (awayDir.LengthSq() > 0.01)
				awayDir.Normalize();
			else
				awayDir = Vector(1, 0, 0);
		}

		if (m_Role == SD_AIRole.BODYGUARD && cfg.BodyguardProtectPlayer)
		{
			PlayerBase owner = GetBodyguardOwner();
			if (owner)
			{
				vector ownerPos = owner.GetPosition();
				return SnapToSafeGround(ownerPos + (awayDir * 8.0), ownerPos);
			}
		}

		if (m_Role == SD_AIRole.GUARD && cfg.GuardsHoldPost)
		{
			vector guardFallback = myPos + (awayDir * Math.Min(cfg.GuardMaxFallbackDist, 12.0));
			if (vector.Distance(guardFallback, m_HomePostPos) > cfg.GuardMaxFallbackDist * 2.0)
				guardFallback = m_HomePostPos;
			return SnapToSafeGround(guardFallback, myPos);
		}

		if (m_Terrain == SD_TerrainType.URBAN && bestBuilding)
		{
			vector minMax[2];
			bestBuilding.GetCollisionBox(minMax);
			float bRadius = Math.Clamp(vector.Distance(minMax[0], minMax[1]) * 0.45, 4.5, 14.0);
			vector exteriorShelter = bestBuilding.GetPosition() + (awayDir * (bRadius + 2.5));
			return SnapToSafeGround(exteriorShelter, myPos);
		}

		if (m_Terrain == SD_TerrainType.FOREST && bestTreeCover)
			return SnapToSafeGround(bestTreeCover.GetPosition() + (awayDir * 3.5), myPos);

		float retreatDist = cfg.RetreatDistanceOpen;
		if (m_Terrain == SD_TerrainType.URBAN)
			retreatDist = cfg.RetreatDistanceUrban;
		else if (m_Terrain == SD_TerrainType.FOREST)
			retreatDist = cfg.RetreatDistanceForest;

		vector lateral = Vector(-awayDir[2], 0, awayDir[0]);
		float sideSign = 1.0;
		if ((m_Unit.GetID() % 2) == 0)
			sideSign = -1.0;

		vector dir = (awayDir * 0.85) + (lateral * 0.35 * sideSign);
		dir.Normalize();

		return SnapToSafeGround(myPos + (dir * retreatDist), myPos);
	}

	protected vector SnapToSafeGround(vector pos, vector fallback)
	{
		if (GetGame().SurfaceIsSea(pos[0], pos[2]) || GetGame().SurfaceIsPond(pos[0], pos[2]))
		{
			vector mid = (pos + fallback) * 0.5;
			if (GetGame().SurfaceIsSea(mid[0], mid[2]) || GetGame().SurfaceIsPond(mid[0], mid[2]))
				return fallback;
			mid[1] = GetGame().SurfaceY(mid[0], mid[2]);
			return mid;
		}
		pos[1] = GetGame().SurfaceY(pos[0], pos[2]);
		return pos;
	}

	//! Safe Non-Suicidal Weapon Scavenge: Closer to AI than to enemy, NOT between AI and shooter!
	protected void FindSafeLoadedWeapon(float radius, vector threatPos, float now)
	{
		eAIGroup group = m_Unit.GetGroup();
		eAIFaction faction = null;
		if (group)
			faction = group.GetFaction();

		vector myPos = m_Unit.GetPosition();
		vector toThreat = vector.Zero;
		if (threatPos != vector.Zero)
		{
			toThreat = vector.Direction(myPos, threatPos);
			toThreat[1] = 0;
			if (toThreat.LengthSq() > 0.01)
				toThreat.Normalize();
		}

		array<Object> objects = new array<Object>();
		GetGame().GetObjectsAtPosition(myPos, radius, objects, null);

		float bestDistSq = radius * radius;
		Weapon_Base bestGun = null;

		for (int i = 0; i < objects.Count(); i++)
		{
			Weapon_Base gun = Weapon_Base.Cast(objects[i]);
			if (!gun || gun.IsDamageDestroyed() || gun.IsSetForDeletion())
				continue;
			if (gun.GetHierarchyParent())
				continue;
			if (faction && !m_Unit.eAI_CanLootWeapon(gun, faction))
				continue;
			if (m_Unit.eAI_GetThreatOverride(gun))
				continue;

			bool hasRound = gun.Expansion_IsChambered();
			if (!hasRound)
			{
				Magazine mag = gun.GetMagazine(gun.GetCurrentMuzzle());
				if (mag && mag.GetAmmoCount() > 0)
					hasRound = true;
			}
			if (!hasRound)
				continue;

			vector gPos = gun.GetPosition();
			float distSq = vector.DistanceSq(myPos, gPos);
			if (distSq >= bestDistSq)
				continue;

			//! Reject guns closer to the enemy OR directly in the enemy's firing line!
			if (threatPos != vector.Zero)
			{
				float enemyToGunSq = vector.DistanceSq(threatPos, gPos);
				if (enemyToGunSq <= distSq || enemyToGunSq < 64.0) //! Must be > 8m from enemy & closer to us
					continue;

				vector toGun = vector.Direction(myPos, gPos);
				toGun[1] = 0;
				if (toGun.LengthSq() > 0.01 && toThreat != vector.Zero)
				{
					toGun.Normalize();
					if (vector.Dot(toGun, toThreat) > 0.78 && distSq > 25.0)
						continue; //! Don't run straight toward shooter for a gun!
				}
			}

			bestDistSq = distSq;
			bestGun = gun;
		}

		if (bestGun)
			m_ScavengeWeapon = bestGun;
		else
			m_LastFailedWeaponScan = now;
	}

	bool TryEmergencySecondarySwap()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.EnableEmergencySidearmSwap || !m_Unit)
			return false;
		if (m_Unit.GetActionManager() && m_Unit.GetActionManager().GetRunningAction())
			return false;

		Weapon_Base currentGun = Weapon_Base.Cast(m_Unit.GetItemInHands());
		if (currentGun && currentGun.Expansion_IsChambered())
			return false;

		array<EntityAI> items = new array<EntityAI>();
		m_Unit.GetInventory().EnumerateInventory(InventoryTraversalType.PREORDER, items);

		Weapon_Base readyBackup = null;
		for (int i = 0; i < items.Count(); i++)
		{
			Weapon_Base w = Weapon_Base.Cast(items[i]);
			if (!w || w == currentGun || w.IsDamageDestroyed())
				continue;
			if (w.Expansion_IsChambered())
			{
				readyBackup = w;
				break;
			}
		}

		if (readyBackup)
		{
			if (currentGun)
				m_Unit.eAI_TakeItemToInventoryDropShoulderImpl(currentGun, true);
			SD_SmartAISettings.SD_Log(m_Unit.ToString() + " emergency CQB swap to " + readyBackup.GetType());
			return m_Unit.eAI_TakeItemToHands(readyBackup);
		}
		return false;
	}

	protected void EnforceNightStealth()
	{
		if (m_Unit.m_Expansion_DaylightVisibility >= 0.45)
			return;

		if (m_Unit.m_Expansion_ActiveVisibilityEnhancers)
		{
			for (int i = m_Unit.m_Expansion_ActiveVisibilityEnhancers.Count() - 1; i >= 0; i--)
			{
				ItemBase lightItem = m_Unit.m_Expansion_ActiveVisibilityEnhancers[i];
				if (lightItem && !lightItem.IsInherited(ItemOptics) && lightItem.HasEnergyManager() && lightItem.GetCompEM().IsWorking() && lightItem.GetCompEM().CanSwitchOff())
					lightItem.GetCompEM().SwitchOff();
			}
		}
	}

	void SendBodyguardCallout(string tag, string message)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.BodyguardRadioCallouts || m_Role != SD_AIRole.BODYGUARD)
			return;

		float now = GetGame().GetTickTime();
		if (tag == m_LastCalloutTag && (now - m_LastBodyguardCalloutTime) < cfg.BodyguardCalloutCooldownSec)
			return;
		if ((now - m_LastBodyguardCalloutTime) < 4.0)
			return;

		PlayerBase owner = GetBodyguardOwner();
		if (owner)
		{
			owner.MessageAction("[Bodyguard] " + message);
			m_LastBodyguardCalloutTime = now;
			m_LastCalloutTag = tag;
		}
	}

	protected void SetRetreatOrHide(float hideRadiusSq, eAITarget target, float now, float lockDuration = 3.5)
	{
		if (m_RetreatPos != vector.Zero && vector.DistanceSq(m_Unit.GetPosition(), m_RetreatPos) <= hideRadiusSq && (!target || !target.m_LOS))
			m_Mode = SD_TacticalMode.HIDE_CONCEAL;
		else
			m_Mode = SD_TacticalMode.RETREAT_COVER;

		m_ModeLockUntil = now + lockDuration;
	}

	protected void DecideTacticalMode(SD_SmartAISettings cfg, SD_SmartAISquadBlackboard bb, float now, float threat, eAITarget target, bool targetIsEnemy, vector threatPos)
	{
		SD_TacticalMode prevMode = m_Mode;

		if (m_ExplosiveDodgePos != vector.Zero)
			m_Mode = SD_TacticalMode.DODGE_EXPLOSIVE;
		else if (m_VehicleDodgePos != vector.Zero)
			m_Mode = SD_TacticalMode.DODGE_VEHICLE;
		else if (threat < 0.25 && !targetIsEnemy)
			m_Mode = SD_TacticalMode.NORMAL;
		else if (cfg.EnablePredatorKiting && target && target.IsCreature() && target.IsAcuteDanger() && m_HasLoadedFirearm && target.GetDistanceSq(true) < 121.0)
			m_Mode = SD_TacticalMode.KITE_PREDATOR;
		else if (m_Unit.GetBrokenLegs() != 0)
			m_Mode = SD_TacticalMode.PINNED_SUPPRESSED;
		else if (m_Role == SD_AIRole.BODYGUARD && cfg.BodyguardProtectPlayer)
			DecideBodyguard(cfg, bb, now, target, threatPos);
		else if (m_Role == SD_AIRole.CIVILIAN && cfg.CiviliansFleeThreat)
			DecideCivilian(threat, target, now);
		else if (m_Role == SD_AIRole.GUARD && cfg.GuardsHoldPost)
			DecideGuard(target, now);
		else
			DecideCombatantUtility(cfg, bb, now, target, targetIsEnemy, threatPos);

		if (cfg.EnableDebugLog && m_Mode != prevMode)
		{
			int hpPct = Math.Round(m_Unit.GetHealth01("", "") * 100.0);
			int distM = 0;
			int hasLOS = 0;
			if (target)
			{
				distM = Math.Round(target.GetDistance());
				if (target.m_LOS)
					hasLOS = 1;
			}
			string modePrevStr = typename.EnumToString(SD_TacticalMode, prevMode);
			string modeNowStr = typename.EnumToString(SD_TacticalMode, m_Mode);
			string roleStr = typename.EnumToString(SD_AIRole, m_Role);
			string cRoleStr = typename.EnumToString(SD_SquadCombatRole, m_CombatRole);
			string terrStr = typename.EnumToString(SD_TerrainType, m_Terrain);
			string p1 = string.Format("[LIVE] %1 (%2/%3): %4 -> %5", m_Unit.GetType(), roleStr, cRoleStr, modePrevStr, modeNowStr);
			string p2 = string.Format(" | HP=%1%% Ammo=%2 Terr=%3 LOS=%4 Dist=%5m Cover=%6 Cas=%7", hpPct, m_HasLoadedFirearm, terrStr, hasLOS, distM, m_Unit.m_eAI_IsInCover, m_SquadCasualtyRatio);
			SD_SmartAISettings.SD_Log(p1 + p2);
		}
	}

	protected void DecideBodyguard(SD_SmartAISettings cfg, SD_SmartAISquadBlackboard bb, float now, eAITarget target, vector threatPos)
	{
		if (!m_HasLoadedFirearm && m_ScavengeWeapon)
		{
			SendBodyguardCallout("SCAVENGE", "Out of ammo! Grabbing a weapon nearby!");
			m_Mode = SD_TacticalMode.SCAVENGE_WEAPON;
			m_ModeLockUntil = now + 3.5;
			return;
		}

		if (IsCriticallyWounded(cfg.BodyguardRetreatHealthRatio))
		{
			SendBodyguardCallout("WOUNDED", "Hit badly! Taking cover to bandage!");
			PlayerBase owner = GetBodyguardOwner();
			bool safeToSmoke = (!owner || vector.DistanceSq(m_Unit.GetPosition(), owner.GetPosition()) >= 64.0 || owner.IsUnconscious() || owner.GetBleedingSourceCount() >= 2);
			if (bb && safeToSmoke && target && target.m_LOS && m_Terrain == SD_TerrainType.OPEN_FIELD && threatPos != vector.Zero)
			{
				if (bb.TryDeployTacticalSmoke(m_Unit, threatPos, m_Role, m_VirtualSmokesLeft, m_LastFailedSmokeScan))
					SendBodyguardCallout("SMOKE", "Popping smoke for cover!");
			}

			SetRetreatOrHide(14.0, target, now, 3.0);
			return;
		}

		if (cfg.EnableSuppressionSystem && m_SuppressionLevel >= cfg.SuppressionPinThreshold && target && target.m_LOS)
		{
			m_Mode = SD_TacticalMode.PINNED_SUPPRESSED;
			return;
		}

		m_Mode = SD_TacticalMode.NORMAL;
	}

	protected void DecideCivilian(float threat, eAITarget target, float now)
	{
		if (threat < 0.30)
		{
			m_Mode = SD_TacticalMode.NORMAL;
			return;
		}

		if (m_RetreatPos != vector.Zero && vector.DistanceSq(m_Unit.GetPosition(), m_RetreatPos) <= 16.0 && (!target || !target.m_LOS))
			m_Mode = SD_TacticalMode.HIDE_CONCEAL;
		else
			m_Mode = SD_TacticalMode.FLEE_CIVILIAN;

		m_ModeLockUntil = now + 3.0;
	}

	protected void DecideGuard(eAITarget target, float now)
	{
		if (!m_HasLoadedFirearm && m_ScavengeWeapon)
		{
			m_Mode = SD_TacticalMode.SCAVENGE_WEAPON;
			m_ModeLockUntil = now + 3.5;
			return;
		}

		if (IsCriticallyWounded() || !m_HasLoadedFirearm)
		{
			SetRetreatOrHide(14.0, target, now, 3.0);
			return;
		}

		m_Mode = SD_TacticalMode.GUARD_DEFEND;
	}

	//! Military Utility AI Decision Engine: weighs wounds, casualties, ammo, terrain, LOS & role cleanly!
	protected void DecideCombatantUtility(SD_SmartAISettings cfg, SD_SmartAISquadBlackboard bb, float now, eAITarget target, bool targetIsEnemy, vector threatPos)
	{
		bool onlyZombie = (target && target.IsZombie() && m_ActiveEnemyCount == 0);
		if (!targetIsEnemy || onlyZombie)
		{
			m_Mode = SD_TacticalMode.NORMAL;
			return;
		}

		bool isMil = (m_Role == SD_AIRole.MILITARY && cfg.MilitaryTacticalDiscipline);
		bool isRaider = (m_Role == SD_AIRole.RAIDER && cfg.RaidersAggressionBoost);
		bool hasLOS = (target && target.m_LOS);
		float distSq = 9999.0;
		if (target)
			distSq = target.GetDistanceSq(true);

		//! 1. Compute Utility Score for RETREAT / WITHDRAW (0.0 - 1.5)
		float retreatScore = 0.0;
		float hpThresh = cfg.SoloRetreatHealthRatio;
		if (isRaider) hpThresh *= 0.72;
		else if (isMil) hpThresh = Math.Min(hpThresh + 0.05, 0.58);

		if (IsCriticallyWounded(hpThresh))
			retreatScore += 0.90;
		if (!m_HasLoadedFirearm)
			retreatScore += 0.85;
		if (cfg.EnableSquadMorale)
		{
			if (m_SquadCasualtyRatio >= cfg.SquadCasualtyPanicRatio)
				retreatScore += 0.85;
			else if (m_SquadSurvivalRatio < cfg.SquadRetreatSurvivalRatio)
				retreatScore += 0.65;

			if (m_SquadAmmoRatio < cfg.SquadRetreatAmmoRatio)
				retreatScore += 0.45;
		}
		if (m_ActiveEnemyCount >= 2 && m_ActiveEnemyCount > m_SquadAlive && m_IsLowAmmo)
			retreatScore += 0.40;
		if (isRaider)
			retreatScore -= 0.20;

		//! 2. Compute Utility Score for SCAVENGE WEAPON
		float scavengeScore = 0.0;
		if (!m_HasLoadedFirearm && m_ScavengeWeapon)
			scavengeScore = 1.05;

		//! 3. Compute Utility Score for PINNED / COVER
		float pinnedScore = 0.0;
		if (cfg.EnableSuppressionSystem && m_SuppressionLevel >= cfg.SuppressionPinThreshold && hasLOS)
			pinnedScore = 0.78;

		//! 4. Compute Utility Score for SNIPER OVERWATCH
		float sniperScore = 0.0;
		if (m_CombatRole == SD_SquadCombatRole.SNIPER_OVERWATCH && m_HasLoadedFirearm && distSq >= (cfg.SniperOverwatchMinDist * cfg.SniperOverwatchMinDist))
		{
			if (m_SniperShotsAtPos >= cfg.SniperRepositionShots && m_RetreatPos != vector.Zero)
			{
				m_SniperShotsAtPos = 0;
				retreatScore = Math.Max(retreatScore, 0.85);
			}
			else
			{
				sniperScore = 0.72;
			}
		}

		//! 5. Compute Utility Score for SAFE PINCER FLANK (STRICTLY FORBIDDEN IN OPEN FIELD!)
		float flankScore = 0.0;
		if (cfg.EnablePincerFlanking && m_Terrain != SD_TerrainType.OPEN_FIELD && m_HasLoadedFirearm && !m_IsLowAmmo && !hasLOS && m_FlankPos != vector.Zero && m_SquadSurvivalRatio >= 0.60 && (isMil || isRaider))
			flankScore = 0.68;

		//! 6. Compute Utility Score for SUPPRESSING COVER (Bounding Overwatch)
		float suppressScore = 0.0;
		if (m_CombatRole == SD_SquadCombatRole.SUPPRESSOR && m_HasLoadedFirearm && m_SquadAlive >= 2 && hasLOS)
			suppressScore = 0.62;

		//! 7. Baseline Direct Combat Engagement
		float engageScore = 0.55;
		if (m_HasLoadedFirearm && hasLOS && distSq < 400.0)
			engageScore += 0.15; //! Close threat -> prioritize immediate return fire!

		//! Pick highest-scoring tactical mode
		if (scavengeScore >= retreatScore && scavengeScore > engageScore)
		{
			m_Mode = SD_TacticalMode.SCAVENGE_WEAPON;
			m_ModeLockUntil = now + 3.5;
			return;
		}

		if (retreatScore >= 0.75)
		{
			//! Bounding Retreat: 1 healthy armed soldier covers while teammates pull back!
			if (bb && isMil && !IsCriticallyWounded(hpThresh) && m_HasLoadedFirearm && m_SquadAlive >= 2 && bb.ClaimCoverSlot(m_Unit.GetID(), 4.5))
			{
				m_Mode = SD_TacticalMode.SUPPRESS_COVER;
				return;
			}

			if (bb && hasLOS && threatPos != vector.Zero && (m_Terrain == SD_TerrainType.OPEN_FIELD || m_SquadCasualtyRatio >= cfg.SquadCasualtyPanicRatio))
				bb.TryDeployTacticalSmoke(m_Unit, threatPos, m_Role, m_VirtualSmokesLeft, m_LastFailedSmokeScan);

			SetRetreatOrHide(20.0, target, now, 4.0);
			return;
		}

		//! Respect lock ONLY if enemy doesn't have direct LOS on us (NEVER freeze in HIDE_CONCEAL while enemy sees us!)
		if (now < m_ModeLockUntil && !hasLOS && (m_Mode == SD_TacticalMode.RETREAT_COVER || m_Mode == SD_TacticalMode.HIDE_CONCEAL))
			return;

		if (pinnedScore > engageScore && pinnedScore >= sniperScore)
		{
			m_Mode = SD_TacticalMode.PINNED_SUPPRESSED;
			return;
		}
		if (sniperScore > engageScore)
		{
			m_Mode = SD_TacticalMode.OVERWATCH_HOLD;
			return;
		}
		if (flankScore > engageScore)
		{
			m_Mode = SD_TacticalMode.PINCER_FLANK;
			return;
		}
		if (suppressScore > engageScore)
		{
			if (bb)
				bb.ClaimCoverSlot(m_Unit.GetID(), 4.5);
			m_Mode = SD_TacticalMode.SUPPRESS_COVER;
			return;
		}

		m_Mode = SD_TacticalMode.NORMAL;
	}

	bool ShouldSuppressFire()
	{
		if (m_Mode == SD_TacticalMode.FLEE_CIVILIAN || m_Mode == SD_TacticalMode.SCAVENGE_WEAPON || m_Mode == SD_TacticalMode.DODGE_VEHICLE || m_Mode == SD_TacticalMode.DODGE_EXPLOSIVE)
			return true;

		//! FIXED #1: In HIDE_CONCEAL, INSTANTLY allow firing if enemy gains LOS and we have a loaded gun!
		if (m_Mode == SD_TacticalMode.HIDE_CONCEAL)
		{
			eAITarget ht = m_Unit.GetTarget();
			if (ht && ht.m_LOS && m_HasLoadedFirearm)
				return false;
			return true;
		}

		if (m_Mode == SD_TacticalMode.RETREAT_COVER)
		{
			eAITarget t = m_Unit.GetTarget();
			if (!t || !m_HasLoadedFirearm || t.GetDistanceSq(true) > 225.0) //! Self-defense return fire up to 15m
				return true;
		}

		return false;
	}

	bool ShouldBlockMelee()
	{
		return (m_Mode == SD_TacticalMode.FLEE_CIVILIAN || m_Mode == SD_TacticalMode.RETREAT_COVER || m_Mode == SD_TacticalMode.DODGE_VEHICLE || m_Mode == SD_TacticalMode.DODGE_EXPLOSIVE || m_Mode == SD_TacticalMode.SCAVENGE_WEAPON);
	}

	bool UpdateStrafeRhythm(float now, out float angle)
	{
		if (now >= m_NextStrafeSwitchTime)
		{
			m_StrafePauseToAim = !m_StrafePauseToAim;
			if (m_StrafePauseToAim)
			{
				m_NextStrafeSwitchTime = now + Math.RandomFloat(0.8, 1.5);
				m_StrafeAngle = 0.0;
			}
			else
			{
				m_NextStrafeSwitchTime = now + Math.RandomFloat(1.3, 2.2);
				if (Math.RandomIntInclusive(0, 1) == 0)
					m_StrafeAngle = Math.RandomFloat(65.0, 112.0);
				else
					m_StrafeAngle = Math.RandomFloat(-112.0, -65.0);
			}
		}

		angle = m_StrafeAngle;
		return !m_StrafePauseToAim;
	}

	//! DayZ-Tuned Combat Stance: CROUCH-first (never grass-blinded!), PRONE only for true snipers >= 110m or broken legs!
	void ApplyTerrainCombatStance(float distSq)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg.EnableSmartStances || m_Unit.eAI_IsChangingStance())
			return;

		float now = GetGame().GetTickTime();
		if (now < m_NextStanceChangeTime)
			return;

		int desired = DayZPlayerConstants.STANCEIDX_ERECT;
		float crouchMinSq = cfg.CrouchCombatMinDist * cfg.CrouchCombatMinDist;
		float proneMinSq = cfg.ProneSniperMinDist * cfg.ProneSniperMinDist;
		bool recentlyHit = (now - m_Unit.m_eAI_LastHitTime) < 4.5;

		if (m_Unit.GetBrokenLegs() != 0)
		{
			desired = DayZPlayerConstants.STANCEIDX_PRONE;
		}
		else if (m_CombatRole == SD_SquadCombatRole.SNIPER_OVERWATCH && distSq >= proneMinSq && !recentlyHit && m_Terrain == SD_TerrainType.OPEN_FIELD)
		{
			desired = DayZPlayerConstants.STANCEIDX_PRONE;
		}
		else if (m_Mode == SD_TacticalMode.PINNED_SUPPRESSED || m_Mode == SD_TacticalMode.SUPPRESS_COVER || m_Mode == SD_TacticalMode.GUARD_DEFEND || m_Mode == SD_TacticalMode.OVERWATCH_HOLD || distSq >= crouchMinSq || m_Unit.m_eAI_IsInCover)
		{
			desired = DayZPlayerConstants.STANCEIDX_CROUCH;
		}

		if (m_Unit.eAI_GetStance() != desired)
		{
			m_Unit.OverrideStance(desired);
			m_NextStanceChangeTime = now + cfg.StanceChangeCooldownSec;
		}
	}

	void UpdateBodyguardOverwatch()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.BodyguardAutoOverwatch || m_Role != SD_AIRole.BODYGUARD)
			return;

		float now = GetGame().GetTickTime();
		if ((now - m_LastOverwatchCheckTime) < 1.5)
			return;
		m_LastOverwatchCheckTime = now;

		PlayerBase owner = GetBodyguardOwner();
		if (!owner || m_Unit.eAI_IsChangingStance() || now < m_NextStanceChangeTime)
			return;

		bool ownerBusy = (owner.IsUnconscious() || (owner.GetActionManager() && owner.GetActionManager().GetRunningAction() != null));
		if (ownerBusy && m_Unit.eAI_GetStance() == DayZPlayerConstants.STANCEIDX_ERECT)
		{
			m_Unit.OverrideStance(DayZPlayerConstants.STANCEIDX_CROUCH);
			m_NextStanceChangeTime = now + cfg.StanceChangeCooldownSec;
		}
	}

	//! Guard Post Return: after combat ends, guards calmly walk back to m_HomePostPos if drifted > 16m
	bool ShouldReturnToGuardPost()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.GuardsHoldPost || m_Role != SD_AIRole.GUARD || m_HomePostPos == vector.Zero)
			return false;

		if (m_Unit.GetThreatToSelf() >= 0.20)
			return false;

		float returnSq = cfg.GuardReturnPostDist * cfg.GuardReturnPostDist;
		return (vector.DistanceSq(m_Unit.GetPosition(), m_HomePostPos) > returnSq);
	}
};
