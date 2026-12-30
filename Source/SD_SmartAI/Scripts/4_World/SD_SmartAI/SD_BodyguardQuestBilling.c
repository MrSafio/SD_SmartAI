#ifdef EXPANSIONMODQUESTS
#ifdef EXPANSIONMODAI
//! ============================================================================
//! SD_BodyguardQuestBilling
//! - Deducts exact Hryvnia fee UPFRONT when a Paid Bodyguard Quest starts
//! - Rejects & cancels cleanly if player has insufficient funds (zero exploit)
//! - Un-passives the spawned Escort VIP so the Bodyguard ACTIVELY fights!
//! Author: Mostafa Zayid
//! ============================================================================
modded class ExpansionQuestObjectiveAIEscortEvent
{
	protected int SD_GetContractPrice(out bool isElite)
	{
		isElite = false;
		if (!m_Quest || !m_Quest.GetQuestConfig())
			return 0;

		SD_SmartAISettings cfg = SD_SmartAISettings.Get();
		if (!cfg)
			return 0;

		int qid = m_Quest.GetQuestConfig().GetID();
		if (qid == cfg.BodyguardTacticalQuestID)
			return cfg.BodyguardTacticalPrice;

		if (qid == cfg.BodyguardEliteQuestID)
		{
			isElite = true;
			return cfg.BodyguardElitePrice;
		}
		return 0;
	}

	protected int SD_CountPlayerCurrency(PlayerBase player, string currencyClass, out array<ItemBase> matchedStacks)
	{
		matchedStacks = new array<ItemBase>();
		if (!player || currencyClass == "")
			return 0;

		string targetLower = currencyClass;
		targetLower.ToLower();

		array<EntityAI> items = new array<EntityAI>();
		player.GetInventory().EnumerateInventory(InventoryTraversalType.PREORDER, items);

		int total = 0;
		for (int i = 0; i < items.Count(); i++)
		{
			ItemBase ib = ItemBase.Cast(items[i]);
			if (!ib || ib.IsDamageDestroyed())
				continue;

			string t = ib.GetType();
			t.ToLower();
			if (t != targetLower)
				continue;

			int qty = Math.Max(ib.GetQuantity(), 1);
			total += qty;
			matchedStacks.Insert(ib);
		}
		return total;
	}

	protected bool SD_DeductPlayerCurrency(PlayerBase player, string currencyClass, int price)
	{
		if (price <= 0)
			return true;

		array<ItemBase> stacks;
		int total = SD_CountPlayerCurrency(player, currencyClass, stacks);
		if (total < price)
			return false;

		int remaining = price;
		for (int i = 0; i < stacks.Count() && remaining > 0; i++)
		{
			ItemBase ib = stacks[i];
			if (!ib)
				continue;

			int qty = Math.Max(ib.GetQuantity(), 1);
			if (qty <= remaining)
			{
				remaining -= qty;
				GetGame().ObjectDelete(ib);
			}
			else
			{
				ib.AddQuantity(-remaining);
				remaining = 0;
			}
		}
		return (remaining == 0);
	}

	override bool OnEventStart()
	{
		bool isElite;
		int price = SD_GetContractPrice(isElite);
		if (price > 0 && m_Quest)
		{
			PlayerBase player = m_Quest.GetPlayer();
			SD_SmartAISettings cfg = SD_SmartAISettings.Get();
			if (!player || !SD_DeductPlayerCurrency(player, cfg.BodyguardCurrencyClass, price))
			{
				if (player)
					player.MessageAction("[Bodyguard] Insufficient funds! Required: " + price.ToString() + " Hryvnia in inventory.");

				m_Quest.SendNotification(new StringLocaliser("Bodyguard Contract Denied"), new StringLocaliser("You need " + price.ToString() + " Hryvnia in your inventory to hire this bodyguard."), ExpansionIcons.GetPath("Error"), COLOR_EXPANSION_NOTIFICATION_ERROR);
				g_Game.GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(m_Quest.CancelQuest, 150, false);
				return false;
			}

			player.MessageAction("[Bodyguard] Paid " + price.ToString() + " Hryvnia. Tactical bodyguard deployed!");
			Print("[SD_SmartAI] Player " + player.GetIdentity().GetName() + " hired Bodyguard (Quest " + m_Quest.GetQuestConfig().GetID().ToString() + ") for " + price.ToString());
		}

		return super.OnEventStart();
	}

	override protected void CreateVIP()
	{
		super.CreateVIP();

		bool isElite;
		int price = SD_GetContractPrice(isElite);
		if (price > 0 && m_VIP)
		{
			//! CRITICAL: Expansion sets AIEscort VIPs passive by default — activate combat AI for Bodyguards!
			m_VIP.eAI_SetPassive(false);
			if (isElite)
				m_VIP.eAI_SetAccuracy(0.78, 0.95);
			else
				m_VIP.eAI_SetAccuracy(0.62, 0.86);

			SD_SmartAISettings.SD_Log("Activated combat bodyguard AI (Elite=" + isElite.ToString() + ")");
		}
	}
};
#endif
#endif
