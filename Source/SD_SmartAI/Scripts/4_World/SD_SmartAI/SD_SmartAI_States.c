//! ============================================================================
//! SD_SmartAI v4.0 - Military Utility AI Tactical State Overrides
//! Author: Mostafa Zayid | Server-Side Only Mod (-serverMod)
//! ============================================================================

//! 1. Tactical Positioning
modded class eAIState_Fighting_Positioning
{
	override void OnExit(string Event, bool Aborted, ExpansionState To)
	{
		super.OnExit(Event, Aborted, To);
		if (unit)
		{
			unit.eAI_SetShouldTakeCover(false);
			unit.OverrideMovementSpeed(false, 0);
		}
	}

	override int OnUpdate(float DeltaTime, int SimulationPrecision)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.Enabled || !unit)
			return super.OnUpdate(DeltaTime, SimulationPrecision);

		if (unit.eAI_IsChangingStance())
			return CONTINUE;

		SD_SmartAIBrain brain = unit.SD_GetBrain();
		brain.Evaluate();

		eAITarget curTgt = unit.GetTarget();
		if (curTgt)
			unit.m_eAI_DistanceToTargetSq = curTgt.GetDistanceSq(true);

		//! --- MODE 0A: LIVE GRENADE DODGE (Highest Survival Priority!) ---
		if (brain.m_Mode == SD_TacticalMode.DODGE_EXPLOSIVE && brain.m_ExplosiveDodgePos != vector.Zero)
		{
			unit.RaiseWeapon(false);
			if (unit.eAI_GetStance() != DayZPlayerConstants.STANCEIDX_ERECT && unit.GetBrokenLegs() == 0)
				unit.Expansion_GetUp(true);
			unit.OverrideMovementDirection(false, 0);
			unit.OverrideMovementSpeed(true, 3);
			unit.OverrideTargetPosition(brain.m_ExplosiveDodgePos, true);
			return EXIT;
		}

		//! --- MODE 0B: ANTI-VEHICLE DODGE ---
		if (brain.m_Mode == SD_TacticalMode.DODGE_VEHICLE && brain.m_VehicleDodgePos != vector.Zero)
		{
			unit.RaiseWeapon(false);
			unit.OverrideMovementDirection(false, 0);
			unit.OverrideMovementSpeed(true, 3);
			unit.OverrideTargetPosition(brain.m_VehicleDodgePos, true);
			return EXIT;
		}

		//! --- BODYGUARD LEASH ---
		if (brain.m_Role == SD_AIRole.BODYGUARD && cfg.BodyguardProtectPlayer)
		{
			PlayerBase owner = brain.GetBodyguardOwner();
			if (owner)
			{
				float leashSq = cfg.BodyguardMaxLeashDist * cfg.BodyguardMaxLeashDist;
				if (vector.DistanceSq(unit.GetPosition(), owner.GetPosition()) > leashSq)
				{
					unit.RaiseWeapon(false);
					unit.OverrideMovementDirection(false, 0);
					unit.OverrideMovementSpeed(true, 3);
					unit.OverrideTargetPosition(owner.GetPosition(), true);
					return EXIT;
				}
			}
		}

		//! --- EMERGENCY CQB SIDEARM SWAP (BEFORE entering Reloading sub-FSM) ---
		if (cfg.EnableEmergencySidearmSwap && curTgt && curTgt.m_LOS && !curTgt.IsItem() && unit.m_eAI_DistanceToTargetSq < 484.0)
		{
			Weapon_Base heldGun = Weapon_Base.Cast(unit.GetItemInHands());
			if (heldGun && !heldGun.Expansion_IsChambered())
			{
				if (brain.TryEmergencySecondarySwap())
					return EXIT;
			}
		}

		//! --- MODE A: SAFE WEAPON SCAVENGE ---
		if (brain.m_Mode == SD_TacticalMode.SCAVENGE_WEAPON && brain.m_ScavengeWeapon && !brain.m_ScavengeWeapon.IsDamageDestroyed() && !brain.m_ScavengeWeapon.GetHierarchyParent())
		{
			vector gunPos = brain.m_ScavengeWeapon.GetPosition();
			float distToGunSq = vector.DistanceSq(unit.GetPosition(), gunPos);

			unit.RaiseWeapon(false);
			unit.OverrideMovementDirection(false, 0);
			unit.OverrideMovementSpeed(true, 3);
			unit.OverrideTargetPosition(gunPos, true);

			if (distToGunSq <= 5.0 && (!unit.GetActionManager() || !unit.GetActionManager().GetRunningAction()))
			{
				ItemBase currentHands = unit.GetItemInHands();
				if (currentHands && currentHands != brain.m_ScavengeWeapon)
					unit.eAI_TakeItemToInventoryDropShoulderImpl(currentHands, true);

				unit.eAI_TakeItemToHands(brain.m_ScavengeWeapon);
				brain.Evaluate(true);
			}
			return EXIT;
		}

		//! --- MODE B: TACTICAL RETREAT OR CIVILIAN FLEE ---
		if (brain.m_Mode == SD_TacticalMode.RETREAT_COVER || brain.m_Mode == SD_TacticalMode.FLEE_CIVILIAN)
		{
			unit.eAI_SetShouldTakeCover(true);
			unit.RaiseWeapon(false);

			if (unit.eAI_GetStance() != DayZPlayerConstants.STANCEIDX_ERECT && unit.GetBrokenLegs() == 0)
				unit.Expansion_GetUp(true);

			if (brain.m_RetreatPos != vector.Zero)
			{
				unit.OverrideTargetPosition(brain.m_RetreatPos, true);
				unit.OverrideMovementDirection(false, 0);
				unit.OverrideMovementSpeed(true, 3);
			}
			return EXIT;
		}

		//! --- MODE C: HIDE & CONCEAL (INSTANT AMBUSH BREAK if enemy gains LOS!) ---
		if (brain.m_Mode == SD_TacticalMode.HIDE_CONCEAL)
		{
			if (curTgt && curTgt.m_LOS && brain.m_HasLoadedFirearm)
			{
				//! Enemy spotted us! Break concealment IMMEDIATELY and engage!
				brain.m_Mode = SD_TacticalMode.NORMAL;
				brain.m_ModeLockUntil = 0.0;
				if (unit.CanRaiseWeapon())
					unit.RaiseWeapon(true);
				return super.OnUpdate(DeltaTime, SimulationPrecision);
			}

			unit.eAI_SetShouldTakeCover(true);
			unit.RaiseWeapon(false);
			unit.OverrideMovementDirection(false, 0);
			unit.OverrideMovementSpeed(true, 0);
			if (unit.eAI_GetStance() != DayZPlayerConstants.STANCEIDX_CROUCH)
				unit.OverrideStance(DayZPlayerConstants.STANCEIDX_CROUCH);
			return EXIT;
		}

		//! --- MODE D: PREDATOR KITING ---
		if (brain.m_Mode == SD_TacticalMode.KITE_PREDATOR)
		{
			int kiteRes = super.OnUpdate(DeltaTime, SimulationPrecision);
			unit.OverrideMovementDirection(true, 180.0);
			unit.OverrideMovementSpeed(true, 2);
			if (unit.CanRaiseWeapon())
				unit.RaiseWeapon(true);
			return kiteRes;
		}

		//! --- MODE E: PINNED / SUPPRESSED (Sprint to cover first, NEVER freeze in open!) ---
		if (brain.m_Mode == SD_TacticalMode.PINNED_SUPPRESSED)
		{
			unit.eAI_SetShouldTakeCover(true);
			if (!unit.m_eAI_IsInCover && unit.GetBrokenLegs() == 0 && brain.m_RetreatPos != vector.Zero)
			{
				unit.RaiseWeapon(false);
				unit.OverrideTargetPosition(brain.m_RetreatPos, true);
				unit.OverrideMovementDirection(false, 0);
				unit.OverrideMovementSpeed(true, 3);
				return EXIT;
			}

			int pinRes = super.OnUpdate(DeltaTime, SimulationPrecision);
			if (unit.m_eAI_IsInCover || unit.GetBrokenLegs() != 0)
				unit.OverrideMovementSpeed(true, 0);
			if (curTgt && curTgt.m_LOS && unit.CanRaiseWeapon())
				unit.RaiseWeapon(true);
			brain.ApplyTerrainCombatStance(unit.m_eAI_DistanceToTargetSq);
			if (cfg.EnableCornerPeeking && unit.m_eAI_IsInCover)
				unit.eAI_UpdateLeanTarget();
			return pinRes;
		}

		//! --- MODE E2: SUPPRESSING / BOUNDING COVER ---
		if (brain.m_Mode == SD_TacticalMode.SUPPRESS_COVER)
		{
			int supRes = super.OnUpdate(DeltaTime, SimulationPrecision);
			unit.eAI_SetShouldTakeCover(true);
			if (unit.m_eAI_IsInCover)
				unit.OverrideMovementSpeed(true, 0);
			if (curTgt && curTgt.m_LOS && unit.CanRaiseWeapon())
				unit.RaiseWeapon(true);
			brain.ApplyTerrainCombatStance(unit.m_eAI_DistanceToTargetSq);
			if (cfg.EnableCornerPeeking && unit.m_eAI_IsInCover)
				unit.eAI_UpdateLeanTarget();
			return supRes;
		}

		//! --- MODE F: SNIPER OVERWATCH HOLD ---
		if (brain.m_Mode == SD_TacticalMode.OVERWATCH_HOLD)
		{
			int owRes = super.OnUpdate(DeltaTime, SimulationPrecision);
			unit.eAI_SetShouldTakeCover(true);
			if (curTgt && curTgt.m_LOS && unit.m_eAI_DistanceToTargetSq >= 2500.0)
			{
				unit.OverrideMovementDirection(false, 0);
				unit.OverrideMovementSpeed(true, 0);
				if (unit.CanRaiseWeapon())
					unit.RaiseWeapon(true);
			}
			brain.ApplyTerrainCombatStance(unit.m_eAI_DistanceToTargetSq);
			return owRes;
		}

		//! --- MODE G: SAFE PINCER FLANK (Urban/Forest + !LOS only) ---
		if (brain.m_Mode == SD_TacticalMode.PINCER_FLANK && brain.m_FlankPos != vector.Zero)
		{
			if (curTgt && !curTgt.m_LOS && vector.DistanceSq(unit.GetPosition(), brain.m_FlankPos) > 16.0)
			{
				unit.eAI_SetShouldTakeCover(true);
				unit.OverrideTargetPosition(brain.m_FlankPos, true);
				unit.OverrideMovementDirection(false, 0);
				unit.OverrideMovementSpeed(true, 3);
				return EXIT;
			}
		}

		//! --- MODE H: NORMAL / GUARD DEFEND + LKP SEARCH ---
		int res = super.OnUpdate(DeltaTime, SimulationPrecision);

		if (!curTgt && brain.m_LastKnownEnemyPos != vector.Zero && brain.m_Role != SD_AIRole.GUARD && brain.m_Role != SD_AIRole.CIVILIAN)
		{
			if (vector.DistanceSq(unit.GetPosition(), brain.m_LastKnownEnemyPos) > 9.0)
			{
				unit.OverrideTargetPosition(brain.m_LastKnownEnemyPos, true);
				unit.OverrideMovementDirection(false, 0);
				unit.OverrideMovementSpeed(true, 1);
			}
			return res;
		}

		if (!curTgt || curTgt.IsItem() || curTgt.IsNoise())
			return res;

		float distSq = unit.m_eAI_DistanceToTargetSq;
		ItemBase hands = unit.GetItemInHands();
		bool hasFirearm = (hands && hands.IsWeapon() && !hands.IsDamageDestroyed());

		if (hasFirearm)
		{
			if (curTgt.m_LOS && unit.CanRaiseWeapon())
				unit.RaiseWeapon(true);

			if (brain.m_Mode == SD_TacticalMode.GUARD_DEFEND)
			{
				unit.eAI_SetShouldTakeCover(true);
				if (unit.m_eAI_IsInCover && curTgt.m_LOS && distSq > 64.0)
				{
					unit.OverrideMovementSpeed(true, 0);
					brain.ApplyTerrainCombatStance(distSq);
					return res;
				}
			}

			//! CQB movement ONLY in Urban or < 14m in open field
			float minStrafeSq = cfg.StrafeMinDist * cfg.StrafeMinDist;
			float maxStrafeSq = cfg.StrafeMaxDist * cfg.StrafeMaxDist;
			if (brain.m_Terrain == SD_TerrainType.OPEN_FIELD)
				maxStrafeSq = 196.0;
			if (cfg.EnableTacticalStrafing && curTgt.m_LOS && !unit.m_eAI_IsInCover && distSq >= minStrafeSq && distSq <= maxStrafeSq)
			{
				float strafeAngle;
				if (brain.UpdateStrafeRhythm(GetGame().GetTickTime(), strafeAngle))
				{
					unit.OverrideMovementDirection(true, strafeAngle);
					unit.OverrideMovementSpeed(true, 2);
				}
				else
				{
					unit.OverrideMovementDirection(false, 0);
					unit.OverrideMovementSpeed(false, 0);
				}
			}

			if (curTgt.m_LOS)
			{
				brain.ApplyTerrainCombatStance(distSq);
				if (cfg.EnableCornerPeeking && unit.m_eAI_IsInCover)
					unit.eAI_UpdateLeanTarget();
			}
		}

		return res;
	}
};

//! 2. Smart Evasion
modded class eAIState_Fighting_Evade
{
	override void OnEntry(string Event, ExpansionState From)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.Enabled || !cfg.EnableSmartEvasion)
		{
			super.OnEntry(Event, From);
			return;
		}

		unit.eAI_ForceSideStep(Math.RandomFloat(0.45, 0.80), null, 0.0, true);
		unit.OverrideMovementSpeed(true, 3);
		eAITarget target = unit.GetTarget();
		if (target)
			unit.OverrideTargetPosition(target);
	}

	override int Guard()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.Enabled || !cfg.EnableSmartEvasion)
			return super.Guard();

		if (unit.GetBrokenLegs() != 0)
			return eAITransition.FAIL;

		int missionTime = g_Game.GetTime();
		if (missionTime - unit.m_eAI_LastEvadeTime < cfg.EvadeCooldownMs)
			return eAITransition.FAIL;

		eAITarget target = unit.GetTarget();
		if (!target || !target.m_LOS)
			return eAITransition.FAIL;

		DayZPlayerImplement targetPlayer = DayZPlayerImplement.Cast(target.GetEntity());
		if (!targetPlayer || !targetPlayer.IsRaised())
			return eAITransition.FAIL;

		Weapon_Base weapon = Weapon_Base.Cast(targetPlayer.GetHumanInventory().GetEntityInHands());
		if (!weapon)
			return eAITransition.FAIL;

		if (unit.eAI_IsDangerousAltitude() || unit.m_eAI_IsOnLadder)
			return eAITransition.FAIL;

		vector fromTargetDir = vector.Direction(targetPlayer.GetPosition(), unit.GetPosition()).Normalized();
		float fromTargetDot = vector.Dot(targetPlayer.Expansion_GetAimDirection(), fromTargetDir);
		if (fromTargetDot < cfg.EvadeAimDotThreshold)
			return eAITransition.FAIL;

		SD_SmartAIBrain brain = unit.SD_GetBrain();
		float chance = cfg.EvadeChance;

		if ((GetGame().GetTickTime() - unit.m_eAI_LastHitTime) < 3.5)
			chance = cfg.EvadeHitBonusChance;
		if (brain.m_Terrain == SD_TerrainType.OPEN_FIELD)
			chance = Math.Min(chance + 0.12, 0.92);
		if (brain.m_Role == SD_AIRole.CIVILIAN || !brain.m_HasLoadedFirearm)
			chance = Math.Min(chance + 0.18, 0.92);

		unit.m_eAI_LastEvadeTime = missionTime;

		if (Math.RandomFloat01() > chance)
			return eAITransition.FAIL;

		return eAITransition.SUCCESS;
	}
};

//! 3. Fire Weapon
modded class eAIState_Fighting_FireWeapon
{
	override int Guard()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && unit)
		{
			SD_SmartAIBrain brain = unit.SD_GetBrain();
			if (brain.ShouldSuppressFire())
				return eAITransition.FAIL;
		}
		return super.Guard();
	}

	override void OnEntry(string Event, ExpansionState From)
	{
		super.OnEntry(Event, From);

		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && unit)
		{
			SD_SmartAIBrain brain = unit.SD_GetBrain();
			if (brain.m_CombatRole == SD_SquadCombatRole.SNIPER_OVERWATCH)
				brain.m_SniperShotsAtPos++;

			if (cfg.EnableCornerPeeking && unit.m_eAI_IsInCover)
				unit.eAI_UpdateLeanTarget();
		}
	}
};

//! 4. Block Melee for Fleeing/Retreating/Dodging Units
modded class eAIState_Fighting_Melee
{
	override int Guard()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && unit)
		{
			SD_SmartAIBrain brain = unit.SD_GetBrain();
			if (brain.ShouldBlockMelee())
				return eAITransition.FAIL;
		}
		return super.Guard();
	}
};

//! 5. Safe Bandaging
modded class eAIState_Bandaging_Self
{
	override void OnEntry(string Event, ExpansionState From)
	{
		super.OnEntry(Event, From);

		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && cfg.EnableSafeBandaging && unit)
		{
			if (!unit.eAI_IsChangingStance() && unit.eAI_GetStance() == DayZPlayerConstants.STANCEIDX_ERECT)
				unit.OverrideStance(DayZPlayerConstants.STANCEIDX_CROUCH);

			SD_SmartAIBrain brain = unit.SD_GetBrain();
			if (brain.m_Role == SD_AIRole.BODYGUARD)
				brain.SendBodyguardCallout("BANDAGE", "Bandaging wounds, cover me!");
		}
	}

	override int Guard()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && cfg.EnableSafeBandaging && unit)
		{
			eAITarget target = unit.GetTarget();
			if (target && !target.IsItem() && target.m_LOS && unit.GetThreatToSelf() >= 0.4)
			{
				bool critical = (unit.GetBleedingSourceCount() >= cfg.CriticalBleedSources || unit.GetHealth01("", "Blood") < cfg.CriticalBloodRatio);
				if (!critical && !unit.m_eAI_IsInCover)
					return eAITransition.FAIL;
			}
		}
		return super.Guard();
	}
};

//! 6. Tactical Reloading
modded class eAIState_Weapon_Reloading
{
	override void OnEntry(string Event, ExpansionState From)
	{
		super.OnEntry(Event, From);

		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && cfg.EnableTacticalReloading && unit)
		{
			if (unit.GetThreatToSelf() >= 0.35)
			{
				unit.eAI_SetShouldTakeCover(true);
				if (!unit.eAI_IsChangingStance() && unit.eAI_GetStance() == DayZPlayerConstants.STANCEIDX_ERECT)
					unit.OverrideStance(DayZPlayerConstants.STANCEIDX_CROUCH);

				SD_SmartAIBrain brain = unit.SD_GetBrain();
				if (brain.m_Role == SD_AIRole.BODYGUARD)
					brain.SendBodyguardCallout("RELOAD", "Reloading! Cover me!");
			}
		}
	}
};

//! 7. Smart Flanking (STRICTLY blocked in OPEN_FIELD!)
modded class eAIState_Flank
{
	override int Guard()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && unit)
		{
			SD_SmartAIBrain brain = unit.SD_GetBrain();
			brain.Evaluate();

			if (brain.m_Role == SD_AIRole.GUARD && cfg.GuardsHoldPost)
				return eAITransition.FAIL;

			if (brain.m_CombatRole == SD_SquadCombatRole.SNIPER_OVERWATCH || brain.m_Role == SD_AIRole.CIVILIAN)
				return eAITransition.FAIL;

			if (brain.m_Terrain == SD_TerrainType.OPEN_FIELD)
				return eAITransition.FAIL;

			if (brain.m_Role == SD_AIRole.BODYGUARD && cfg.BodyguardProtectPlayer)
			{
				PlayerBase owner = brain.GetBodyguardOwner();
				if (owner && vector.DistanceSq(unit.GetPosition(), owner.GetPosition()) > (cfg.BodyguardMaxLeashDist * cfg.BodyguardMaxLeashDist * 0.5))
					return eAITransition.FAIL;
			}

			if (brain.m_Mode == SD_TacticalMode.RETREAT_COVER || brain.m_Mode == SD_TacticalMode.HIDE_CONCEAL || brain.m_Mode == SD_TacticalMode.SCAVENGE_WEAPON || brain.m_Mode == SD_TacticalMode.PINNED_SUPPRESSED || brain.m_Mode == SD_TacticalMode.DODGE_VEHICLE || brain.m_Mode == SD_TacticalMode.DODGE_EXPLOSIVE)
				return eAITransition.FAIL;
		}
		return super.Guard();
	}
};

//! 8. Non-Combat States: Grenade & Vehicle Dodge + Guard Return to Post + Bodyguard Auto-Overwatch
modded class eAIState_Idle
{
	override int OnUpdate(float DeltaTime, int SimulationPrecision)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && unit)
		{
			SD_SmartAIBrain brain = unit.SD_GetBrain();
			if (brain.CheckImmediateHazards())
			{
				vector dodgePos = brain.m_ExplosiveDodgePos;
				if (dodgePos == vector.Zero)
					dodgePos = brain.m_VehicleDodgePos;
				if (dodgePos != vector.Zero)
				{
					unit.OverrideTargetPosition(dodgePos, true);
					unit.OverrideMovementSpeed(true, 3);
					return EXIT;
				}
			}

			if (brain.ShouldReturnToGuardPost())
			{
				unit.OverrideTargetPosition(brain.m_HomePostPos, true);
				unit.OverrideMovementSpeed(true, 1);
				return EXIT;
			}

			brain.UpdateBodyguardOverwatch();
		}
		return super.OnUpdate(DeltaTime, SimulationPrecision);
	}
};

modded class eAIState_TraversingWaypoints
{
	override int OnUpdate(float DeltaTime, int SimulationPrecision)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && unit)
		{
			SD_SmartAIBrain brain = unit.SD_GetBrain();
			if (brain.CheckImmediateHazards())
			{
				vector dodgePos = brain.m_ExplosiveDodgePos;
				if (dodgePos == vector.Zero)
					dodgePos = brain.m_VehicleDodgePos;
				if (dodgePos != vector.Zero)
				{
					unit.OverrideTargetPosition(dodgePos, true);
					unit.OverrideMovementSpeed(true, 3);
					return EXIT;
				}
			}
		}
		return super.OnUpdate(DeltaTime, SimulationPrecision);
	}
};

modded class eAIState_FollowFormation
{
	override int OnUpdate(float DeltaTime, int SimulationPrecision)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && unit)
		{
			SD_SmartAIBrain brain = unit.SD_GetBrain();
			if (brain.CheckImmediateHazards())
			{
				vector dodgePos = brain.m_ExplosiveDodgePos;
				if (dodgePos == vector.Zero)
					dodgePos = brain.m_VehicleDodgePos;
				if (dodgePos != vector.Zero)
				{
					unit.OverrideTargetPosition(dodgePos, true);
					unit.OverrideMovementSpeed(true, 3);
					return EXIT;
				}
			}
			brain.UpdateBodyguardOverwatch();
		}
		return super.OnUpdate(DeltaTime, SimulationPrecision);
	}
};

//! 9. Anti-Distraction Looting
modded class eAIState_TakeItemToInventory
{
	override int Guard()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (cfg && cfg.Enabled && cfg.BlockCombatLooting && unit)
		{
			if (unit.GetThreatToSelf() >= 0.4)
				return eAITransition.FAIL;

			eAITarget target = unit.GetTarget();
			if (target && !target.IsItem() && target.m_LOS)
				return eAITransition.FAIL;
		}
		return super.Guard();
	}
};
