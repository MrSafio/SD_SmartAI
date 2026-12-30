# SD_SmartAI v4.0 — Military Utility AI for DayZ Expansion

**Author:** Mostafa Zayid  
**Type:** Server-Side Only Mod (`-serverMod=@SD_SmartAI` — no client download required)  
**Requires:** DayZ Expansion Core, DayZ Expansion AI, DayZ Expansion Quests

## Overview
`SD_SmartAI` is a modular, server-side tactical AI overhaul for **DayZ Expansion AI** built around a **Military Utility AI** decision engine, squad blackboard coordination, local terrain awareness, and a paid time-based **Tactical Bodyguard** quest system.

## Key Features (v4.0)
- **Military Utility AI Brain (`SD_SmartAIBrain.c`):** Weighs personal wounds, blood/bleeding, squad dead & unconscious casualty ratios, ammo status, local terrain, enemy LOS, distance, and faction role.
- **Squad Blackboard (`SD_SmartAISquadBlackboard.c`):**
  - Friendly-fire safe **Radio Alert Propagation** to squadmates and nearby allied squads (`110m`).
  - **Bounding Overwatch** slots (healthy armed soldiers lay covering fire while teammates withdraw or maneuver).
  - **Proximity-Scoped Terrain Cache** (`18m` reuse radius) to keep server FPS high while avoiding cross-squad Urban/Open mismatch.
  - **Tactical Smoke & Frag Grenades** with real `SetVelocity()` throw physics, two-segment `RaycastRV` arc validation, and strict `20m` min distance / `18m` friendly & squadmate blast exclusion.
- **Real-Warfare Terrain & Survival Doctrine:**
  - **Urban:** Retreats to exterior sheltered wall/corner (`GetCollisionBox`), CQB movement, corner peeking (`eAI_UpdateLeanTarget`), raycast-verified flanking only when out of LOS.
  - **Open Field:** Strictly forbids suicidal flanking and mid-range sideways strafing; prioritizes crouch/cover/smoke withdrawal.
  - **Instant Ambush Break:** Immediately breaks `HIDE_CONCEAL` and opens fire if an enemy gains direct LOS.
  - **Live Explosive & Vehicle Dodge:** Sprints away from unpinned live frag grenades (`14m`) and dodges speeding vehicles (`32m`) in both combat and patrol states.
  - **DayZ-Tuned Stances:** Crouch-first combat with 3s hysteresis (avoids grass-blinding prone); prone reserved for true snipers (`>= 110m`) or broken legs.
  - **Safe Weapon Scavenging & CQB Sidearm Swap:** Only scavenges loose ground weapons closer to the AI than to the enemy; swaps to a chambered backup pistol before reloading in CQB.
  - **Night Light Discipline:** Uses Expansion's `m_Expansion_DaylightVisibility` to disable hand/weapon lights and headtorches when retreating or hiding in the dark.
- **Faction & Role Doctrines:**
  - `MILITARY`, `GUARD` (holds post & returns to `m_HomePostPos` after combat), `RAIDER`, `CIVILIAN` (flees danger), `BODYGUARD` (protects player leader, compass-bearing radio callouts, auto-overwatch when player bandages/loots, smart smoke discipline).
- **Paid Time-Based Bodyguard Quests (`SD_BodyguardQuestBilling.c`):**
  - Deducts currency (`ExpansionBanknoteHryvnia`) upfront on contract start with automatic cancellation on insufficient funds.
  - Activates combat AI (`eAI_SetPassive(false)`) and configures accuracy per contract tier (30m Tactical / 1h Elite).

## Repository Structure
- `Source/SD_SmartAI/` — Enforce Script source (`config.cpp`, `3_Game`, `4_World`)
- `Configs/Settings.json` — Default server configuration (`$profile:SD_SmartAI/Settings.json`)
- `Quests_And_Loadouts/` — Ready-to-use Expansion Quests (`Quest_201`, `Quest_202`, `AIVIP` objectives) and Loadouts (`SD_BodyguardLoadout`, `SD_BodyguardEliteLoadout`)

## Installation
1. Pack `Source/SD_SmartAI` into `@SD_SmartAI/Addons/SD_SmartAI.pbo` (prefix `SD_SmartAI`).
2. Add `-serverMod=@SD_SmartAI` to your DayZ Server launch parameters.
3. Copy `Configs/Settings.json` to `<profiles>/SD_SmartAI/Settings.json`.
4. (Optional) Copy `Quests_And_Loadouts/` files into your `<profiles>/ExpansionMod/` folders.
