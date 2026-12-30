class CfgPatches
{
	class SD_SmartAI
	{
		units[] = {};
		weapons[] = {};
		requiredVersion = 0.1;
		requiredAddons[] =
		{
			"DZ_Data",
			"DZ_Scripts",
			"DayZExpansion_Core_Scripts",
			"DayZExpansion_AI_Scripts",
			"DayZExpansion_Quests_Scripts"
		};
	};
};

class CfgMods
{
	class SD_SmartAI
	{
		dir = "SD_SmartAI";
		name = "SD Smart Tactical AI";
		credits = "Mostafa Zayid";
		author = "Mostafa Zayid";
		version = "4.0";
		type = "mod";
		dependencies[] = {"Game", "World"};
		class defs
		{
			class gameScriptModule
			{
				value = "";
				files[] = {"SD_SmartAI/Scripts/3_Game"};
			};
			class worldScriptModule
			{
				value = "";
				files[] = {"SD_SmartAI/Scripts/4_World"};
			};
		};
	};
};
