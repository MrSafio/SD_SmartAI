//! ============================================================================
//! SD_SmartAISquadBlackboard v4.0
//!   - Auto-cleaned registry per eAIGroup (safe with Enforce Script private m_ID)
//!   - Local-Proximity Shared Terrain Cache (only shared within 18m of scanner!)
//!   - Full-Arc Raycast Grenade Safety + 18m Friendly/Squadmate Exclusion
//!   - Real SetVelocity Grenade & Smoke Throw Physics (+ 60ms wake retry)
//!   - Bounding Overwatch Slots + Decaying Casualty Counter + Radio Relay
//! Author: Mostafa Zayid
//! ============================================================================
class SD_SmartAISquadBlackboard
{
	protected static ref map<int, ref SD_SmartAISquadBlackboard> s_Blackboards = new map<int, ref SD_SmartAISquadBlackboard>();
	protected static float s_LastCleanupTime = 0.0;

	eAIGroup m_Group;

	//! Proximity-Scoped Terrain Cache (valid only within 18m of m_LastTerrainScanPos)
	int m_CachedTerrain = 0;
	vector m_LastTerrainScanPos = vector.Zero;
	float m_LastTerrainScanTime = -999.0;
	Object m_BestBuilding = null;
	Object m_BestTreeCover = null;

	//! Shared LKP Memory
	vector m_SharedLKP = vector.Zero;
	float m_SharedLKPTime = -999.0;

	//! Bounding Overwatch Slot
	int m_CoveringUnitID = -1;
	float m_CoverSlotUntil = 0.0;

	//! Decaying Recent Casualty Counter
	int m_RecentCasualties = 0;
	float m_LastCasualtyTime = -999.0;

	//! Squad Cooldowns
	float m_LastFormationChange = -999.0;
	float m_LastRadioAlert = -999.0;
	float m_LastSmokeTime = -999.0;
	float m_LastFragTime = -999.0;

	void SD_SmartAISquadBlackboard(eAIGroup group)
	{
		m_Group = group;
	}

	static SD_SmartAISquadBlackboard GetForGroup(eAIGroup group)
	{
		if (!group)
			return null;

		float now = GetGame().GetTickTime();
		if ((now - s_LastCleanupTime) > 60.0)
		{
			s_LastCleanupTime = now;
			CleanupStale();
		}

		int gid = group.GetID();
		SD_SmartAISquadBlackboard bb;
		if (s_Blackboards.Find(gid, bb) && bb && bb.m_Group == group)
			return bb;

		bb = new SD_SmartAISquadBlackboard(group);
		s_Blackboards.Set(gid, bb);
		return bb;
	}

	protected static void CleanupStale()
	{
		array<int> toRemove = new array<int>();
		for (int i = 0; i < s_Blackboards.Count(); i++)
		{
			int key = s_Blackboards.GetKey(i);
			SD_SmartAISquadBlackboard bb = s_Blackboards.GetElement(i);
			if (!bb || !bb.m_Group || bb.m_Group.Count() == 0)
				toRemove.Insert(key);
		}
		for (int j = 0; j < toRemove.Count(); j++)
			s_Blackboards.Remove(toRemove[j]);
	}

	void OnMemberKilled()
	{
		m_RecentCasualties++;
		m_LastCasualtyTime = GetGame().GetTickTime();
	}

	int GetRecentCasualties()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		float now = GetGame().GetTickTime();
		if (m_RecentCasualties > 0 && (now - m_LastCasualtyTime) > cfg.CasualtyMemorySeconds)
			m_RecentCasualties = 0;
		return m_RecentCasualties;
	}

	void UpdateSharedLKP(vector pos)
	{
		if (pos != vector.Zero)
		{
			m_SharedLKP = pos;
			m_SharedLKPTime = GetGame().GetTickTime();
		}
	}

	vector GetValidSharedLKP()
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (m_SharedLKP != vector.Zero && (GetGame().GetTickTime() - m_SharedLKPTime) <= cfg.LKP_MemorySeconds)
			return m_SharedLKP;
		return vector.Zero;
	}

	bool ClaimCoverSlot(int unitID, float duration = 4.5)
	{
		float now = GetGame().GetTickTime();
		if (m_CoveringUnitID == unitID || now > m_CoverSlotUntil)
		{
			m_CoveringUnitID = unitID;
			m_CoverSlotUntil = now + duration;
			return true;
		}
		return false;
	}

	//! Check if squad terrain cache is fresh AND close enough (within 18m) to this unit
	bool CanReuseTerrainCache(vector unitPos)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		float now = GetGame().GetTickTime();
		if ((now - m_LastTerrainScanTime) >= cfg.TerrainScanIntervalSec)
			return false;
		if (m_LastTerrainScanPos == vector.Zero)
			return false;
		return (vector.DistanceSq(unitPos, m_LastTerrainScanPos) <= 324.0); //! 18m radius
	}

	//! Scan local terrain around centerPos and store best exterior building & tree cover
	static int ScanLocalTerrain(vector centerPos, vector threatPos, out Object bestBld, out Object bestTree)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		bestBld = null;
		bestTree = null;

		array<Object> objects = new array<Object>();
		GetGame().GetObjectsAtPosition(centerPos, cfg.UrbanScanRadius, objects, null);

		int bldCount = 0;
		int treeCount = 0;

		vector awayDir = vector.Zero;
		if (threatPos != vector.Zero)
		{
			awayDir = vector.Direction(threatPos, centerPos);
			awayDir[1] = 0;
			if (awayDir.LengthSq() > 0.01)
				awayDir.Normalize();
		}

		float bestBldScore = -99999.0;
		float bestTreeScore = -99999.0;

		for (int i = 0; i < objects.Count(); i++)
		{
			Object obj = objects[i];
			if (!obj)
				continue;

			vector objPos = obj.GetPosition();
			float dist = vector.Distance(centerPos, objPos);
			if (dist < 2.5)
				continue;

			vector toObj = vector.Direction(centerPos, objPos);
			toObj[1] = 0;
			if (toObj.LengthSq() > 0.01)
				toObj.Normalize();

			float awayAlign = 0.0;
			if (awayDir != vector.Zero)
				awayAlign = vector.Dot(toObj, awayDir);

			BuildingBase bld = BuildingBase.Cast(obj);
			if (bld && bld.GetDoorCount() > 0)
			{
				bldCount++;
				float bScore = (awayAlign * 30.0) - dist;
				if (bScore > bestBldScore)
				{
					bestBldScore = bScore;
					bestBld = bld;
				}
			}
			else if (obj.IsTree() || obj.IsBush() || obj.IsRock())
			{
				if (obj.IsTree())
					treeCount++;

				if (awayAlign > -0.15)
				{
					float tScore = (awayAlign * 25.0) - (dist * 0.6);
					if (tScore > bestTreeScore)
					{
						bestTreeScore = tScore;
						bestTree = obj;
					}
				}
			}
		}

		if (bldCount >= cfg.UrbanBuildingThreshold)
			return 2; //! URBAN
		if (treeCount >= cfg.ForestTreeThreshold)
			return 1; //! FOREST
		return 0; //! OPEN_FIELD
	}

	void StoreTerrainCache(vector centerPos, int terrain, Object bestBld, Object bestTree)
	{
		m_LastTerrainScanTime = GetGame().GetTickTime();
		m_LastTerrainScanPos = centerPos;
		m_CachedTerrain = terrain;
		m_BestBuilding = bestBld;
		m_BestTreeCover = bestTree;
	}

	void UpdateDynamicFormation(int role, int terrain, bool inCombat)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.EnableDynamicFormations || !m_Group || m_Group.Count() < 2)
			return;

		float now = GetGame().GetTickTime();
		if ((now - m_LastFormationChange) < 10.0)
			return;

		string desired = "Vee";
		if (role == 2)
			desired = "Circle";
		else if (inCombat)
		{
			if (terrain == 2)
				desired = "File";
			else
				desired = "Wall";
		}
		else if (terrain == 2)
			desired = "File";
		else if (terrain == 1)
			desired = "Column";

		eAIFormation current = m_Group.GetFormation();
		if (current && current.GetName() == desired)
			return;

		float oldScale = 1.0;
		if (current)
			oldScale = current.GetScale();

		eAIFormation nextForm = eAIFormation.Create(desired);
		if (nextForm)
		{
			nextForm.SetScale(oldScale);
			m_Group.SetFormation(nextForm);
			m_LastFormationChange = now;
		}
	}

	void BroadcastRadioAlert(eAIBase caller, EntityAI attacker)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.EnableRadioSquadAlert || !caller || !attacker || !m_Group)
			return;

		eAIFaction myFaction = m_Group.GetFaction();
		if (!myFaction || myFaction.IsPassive() || myFaction.IsObserver())
			return;

		float now = GetGame().GetTickTime();
		if ((now - m_LastRadioAlert) < 4.0)
			return;

		EntityAI realAttacker = attacker;
		Man rootMan = attacker.GetHierarchyRootPlayer();
		if (rootMan)
			realAttacker = rootMan;

		if (!realAttacker || realAttacker == caller)
			return;

		DayZPlayerImplement attackerPlayer;
		if (Class.CastTo(attackerPlayer, realAttacker))
		{
			eAIGroup attackerGroup = attackerPlayer.GetGroup();
			if (attackerGroup)
			{
				if (attackerGroup == m_Group)
					return;
				if (attackerGroup.GetFaction() && attackerGroup.GetFaction().IsFriendly(myFaction))
					return;
			}
			if (!caller.PlayerIsEnemy(attackerPlayer))
				return;
		}

		eAITargetInformation targetInfo = eAITargetInformation.GetTargetInformation(realAttacker);
		if (!targetInfo)
			return;

		m_LastRadioAlert = now;
		UpdateSharedLKP(realAttacker.GetPosition());

		m_Group.AddTarget(caller, targetInfo, 30000, true, 0.85);

		array<ref eAIGroup> allGroups = eAIGroup.GetAll();
		if (!allGroups)
			return;

		vector callerPos = caller.GetPosition();
		float radiusSq = cfg.RadioAlertRadius * cfg.RadioAlertRadius;

		for (int i = 0; i < allGroups.Count(); i++)
		{
			eAIGroup other = allGroups[i];
			if (!other || other == m_Group || other.Count() == 0)
				continue;

			eAIFaction otherFaction = other.GetFaction();
			if (!otherFaction || otherFaction.IsPassive() || otherFaction.IsObserver())
				continue;

			if (!myFaction.IsFriendly(otherFaction))
				continue;

			DayZPlayerImplement otherLeader = other.GetLeader();
			if (!otherLeader || !otherLeader.IsAlive())
				continue;

			if (vector.DistanceSq(callerPos, otherLeader.GetPosition()) <= radiusSq)
				other.AddTarget(caller, targetInfo, 25000, true, 0.75);
		}
	}

	bool TryDeployTacticalSmoke(eAIBase unit, vector threatPos, int role, inout int virtualSmokesLeft, inout float lastFailedScan)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.EnableTacticalSmoke || !unit || threatPos == vector.Zero)
			return false;

		float now = GetGame().GetTickTime();
		if ((now - m_LastSmokeTime) < cfg.SmokeCooldownSec)
			return false;

		Grenade_Base invSmoke = null;
		if ((now - lastFailedScan) >= 10.0)
		{
			invSmoke = FindGrenadeInInventory(unit, true);
			if (!invSmoke)
				lastFailedScan = now;
		}

		bool isTacticalRole = (role == 1 || role == 5 || role == 2);
		bool canVirtual = (!invSmoke && isTacticalRole && virtualSmokesLeft > 0);
		if (!invSmoke && !canVirtual)
			return false;

		vector myPos = unit.GetPosition();
		vector dir = vector.Direction(myPos, threatPos);
		dir[1] = 0;
		if (dir.LengthSq() < 0.01)
			dir = unit.GetDirection();
		else
			dir.Normalize();

		vector launchPos = myPos + (dir * 1.4) + Vector(0, 1.55, 0);
		vector targetSmokePos = myPos + (dir * 12.0) + Vector(0, 1.2, 0);
		if (!HasClearThrowArc(unit, launchPos, targetSmokePos))
			return false;

		Grenade_Base smokeObj = null;
		if (invSmoke)
		{
			unit.ServerDropEntity(invSmoke);
			invSmoke.SetPosition(launchPos);
			smokeObj = invSmoke;
		}
		else
		{
			smokeObj = Grenade_Base.Cast(GetGame().CreateObjectEx("M18SmokeGrenade_White", launchPos, ECE_NONE));
			virtualSmokesLeft--;
		}

		if (smokeObj)
		{
			smokeObj.Unpin();
			vector smokeVel = (dir * 11.5) + Vector(0, 4.8, 0);
			SetVelocity(smokeObj, smokeVel);
			g_Game.GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(SD_ApplyLaunchVelocity, 60, false, smokeObj, smokeVel);
			m_LastSmokeTime = now;
			SD_SmartAISettings.SD_Log(unit.ToString() + " threw tactical smoke screen.");
			return true;
		}
		return false;
	}

	static void SD_ApplyLaunchVelocity(EntityAI obj, vector vel)
	{
		if (obj && !obj.IsDamageDestroyed())
			SetVelocity(obj, vel);
	}

	//! Full-Arc Raycast + 18m Squad/Friendly Exclusion + SetVelocity Frag Throw
	bool TryThrowTacticalFrag(eAIBase unit, vector targetPos, int role, inout float lastFailedScan)
	{
		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg || !cfg.EnableTacticalFrag || !unit || targetPos == vector.Zero || role == 3)
			return false;

		float now = GetGame().GetTickTime();
		if ((now - m_LastFragTime) < cfg.FragCooldownSec)
			return false;
		if ((now - lastFailedScan) < 10.0)
			return false;

		vector myPos = unit.GetPosition();
		float dist = vector.Distance(myPos, targetPos);
		if (dist < Math.Max(cfg.FragMinDist, 20.0) || dist > cfg.FragMaxDist)
			return false;

		if (m_Group)
		{
			for (int mIdx = 0; mIdx < m_Group.Count(); mIdx++)
			{
				DayZPlayerImplement mate = m_Group.GetMember(mIdx);
				if (mate && mate.IsAlive() && vector.DistanceSq(mate.GetPosition(), targetPos) < 324.0) //! 18m
					return false;
			}
		}

		if (IsAnyFriendlyNear(unit, targetPos, 18.0))
			return false;

		vector dir = vector.Direction(myPos, targetPos);
		dir[1] = 0;
		if (dir.LengthSq() < 0.01)
			return false;
		dir.Normalize();

		vector launchPos = myPos + (dir * 1.4) + Vector(0, 1.65, 0);
		if (!HasClearThrowArc(unit, launchPos, targetPos + Vector(0, 1.4, 0)))
			return false;

		Grenade_Base invFrag = FindGrenadeInInventory(unit, false);
		if (!invFrag)
		{
			lastFailedScan = now;
			return false;
		}

		unit.ServerDropEntity(invFrag);
		invFrag.SetPosition(launchPos);
		invFrag.Unpin();

		float vy = Math.Clamp(6.2 + (dist * 0.14), 6.5, 11.5);
		float flightTime = (2.0 * vy) / 9.81;
		float vx = Math.Clamp(dist / Math.Max(flightTime, 0.8), 8.5, 22.0);
		vector fragVel = (dir * vx) + Vector(0, vy, 0);
		SetVelocity(invFrag, fragVel);
		g_Game.GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(SD_ApplyLaunchVelocity, 60, false, invFrag, fragVel);

		m_LastFragTime = now;
		SD_SmartAISettings.SD_Log(unit.ToString() + " threw tactical frag at " + dist.ToString() + "m.");
		return true;
	}

	//! Full two-segment ballistic arc check (start -> apex -> target) to avoid trees/walls/roofs!
	static bool HasClearThrowArc(Object ignoreObj, vector startPos, vector endPos)
	{
		vector apex = ((startPos + endPos) * 0.5) + Vector(0, 3.8, 0);
		vector hitPos, hitNormal;
		int hitComp;
		set<Object> results = new set<Object>();

		//! Segment 1: Launch to Apex (must be completely clear within 12m!)
		if (DayZPhysics.RaycastRV(startPos, apex, hitPos, hitNormal, hitComp, results, null, ignoreObj, false, false, ObjIntersectView, 0.25))
		{
			if (vector.DistanceSq(startPos, hitPos) < 144.0)
				return false;
		}

		//! Segment 2: Apex to Target (must not hit an early wall/tree far short of target!)
		results.Clear();
		if (DayZPhysics.RaycastRV(apex, endPos, hitPos, hitNormal, hitComp, results, null, ignoreObj, false, false, ObjIntersectView, 0.25))
		{
			if (vector.DistanceSq(hitPos, endPos) > 25.0)
				return false;
		}

		return true;
	}

	static bool IsAnyFriendlyNear(eAIBase unit, vector center, float radius)
	{
		vector min = Vector(center[0] - radius, center[1] - radius, center[2] - radius);
		vector max = Vector(center[0] + radius, center[1] + radius, center[2] + radius);
		array<EntityAI> entities = {};
		DayZPlayerUtils.SceneGetEntitiesInBox(min, max, entities);

		float rSq = radius * radius;
		for (int i = 0; i < entities.Count(); i++)
		{
			DayZPlayerImplement p = DayZPlayerImplement.Cast(entities[i]);
			if (!p || !p.IsAlive())
				continue;
			if (vector.DistanceSq(p.GetPosition(), center) > rSq)
				continue;
			if (!unit.PlayerIsEnemy(p))
				return true;
		}
		return false;
	}

	static Grenade_Base FindGrenadeInInventory(eAIBase unit, bool wantSmoke)
	{
		if (!unit)
			return null;

		array<EntityAI> items = new array<EntityAI>();
		unit.GetInventory().EnumerateInventory(InventoryTraversalType.PREORDER, items);

		for (int i = 0; i < items.Count(); i++)
		{
			Grenade_Base g = Grenade_Base.Cast(items[i]);
			if (!g || g.IsDamageDestroyed() || !g.IsPinned())
				continue;

			bool isSmoke = g.IsInherited(SmokeGrenadeBase);
			if (wantSmoke && isSmoke)
				return g;
			if (!wantSmoke && !isSmoke)
				return g;
		}
		return null;
	}

	static string GetCompassBearing(vector fromPos, vector toPos)
	{
		vector dir = vector.Direction(fromPos, toPos);
		float angle = Math.Atan2(dir[0], dir[2]) * Math.RAD2DEG;
		if (angle < 0)
			angle += 360.0;

		if (angle >= 337.5 || angle < 22.5) return "North";
		if (angle < 67.5) return "North-East";
		if (angle < 112.5) return "East";
		if (angle < 157.5) return "South-East";
		if (angle < 202.5) return "South";
		if (angle < 247.5) return "South-West";
		if (angle < 292.5) return "West";
		return "North-West";
	}
};
