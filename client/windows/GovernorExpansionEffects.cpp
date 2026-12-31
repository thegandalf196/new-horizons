/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorExpansionEffects.h"
#include "GovernorProjectUI.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"

namespace governorProjectUI
{
namespace
{
std::string number(int value)
{
	return std::to_string(value);
}

std::optional<std::string> factionProgramEffect(newHorizonsGovernors::ProjectType type, int rank)
{
	using newHorizonsGovernors::ProjectType;
	switch(type)
	{
		case ProjectType::POST_HORSES:
			return "+" + number(4 * rank) + "% Movement on claimed land";
		case ProjectType::ROYAL_STABLES:
			return "Stables visitors +" + number(rank) + " Morale";
		case ProjectType::FOUNTAIN_PILGRIMAGE:
			return rank < 3 ? "Blessing lasts " + number(rank + 1) + " combats" : "Blessing gives +3 Luck";
		case ProjectType::FIRE_ADEPTS:
			return rank < 3 ? "Leads to rank 3: Order of Fire +1 Spell Power" : "Order of Fire +1 Spell Power";
		case ProjectType::INFERNAL_PACT:
			return "Devilish Presence -" + number(rank) + " more Luck";
		case ProjectType::AMPLIFIER_ATTUNEMENT:
			return "Amplifier +" + number(2 * rank) + " pp raising";
		case ProjectType::PORTAL_ATTUNEMENT:
			return "Keep " + number(10 * rank) + "% Movement after Portal";
		case ProjectType::WAR_SEMINARS:
			return "Weekly " + number(4 * rank) + "% Experience";
		case ProjectType::BALLISTA_CREWS:
			return "Yard training +" + number(5 * rank) + " Siege";
		case ProjectType::BLOOD_RITES:
			return "Obelisk +" + number(2 * rank) + "% damage";
		case ProjectType::PHOENIX_ROOKERY:
			return "+" + number(rank) + " Firebird growth";
		default:
			return std::nullopt;
	}
}
}

std::optional<std::string> expansionProjectEffect(newHorizonsGovernors::ProjectType type,
	const newHorizonsGovernors::ProjectQuote & quote, const CGObjectInstance * target)
{
	using newHorizonsGovernors::ProjectType;
	switch(type)
	{
		case ProjectType::FISHERY:
		{
			// Released rules keep the Gold Fishery and its ordinary effect text.
			const auto * town = dynamic_cast<const CGTownInstance *>(target);
			if(!town || !newHorizonsGovernors::projectExpansionEnabled(*town->cb))
				return std::nullopt;
			return quote.weeklyGrowthIncrease.empty() ? "No extra growth at current coverage"
				: "+" + std::to_string(quote.weeklyGrowthIncrease.front().second) + " each core line/week";
		}
		case ProjectType::TAX_REFORM:
			return "+" + costText(quote.dailyIncomeIncrease) + "/day";
		case ProjectType::PUBLIC_WORKS:
			return "+1 building order/week";
		case ProjectType::COMMODITY_EXCHANGE:
			return "Better resource trades here";
		case ProjectType::FORESTRY:
			return "-" + std::to_string(quote.constructionWoodDiscountIncrease) + " Wood/building order";
		case ProjectType::ARMORY_DRILLS:
			return "Weekly drill for a visiting hero";
		case ProjectType::SCRIPTORIUM:
			return "Copies this spell to the Guild";
		case ProjectType::OSSUARY_RITES:
			return "Lossless Transformer allowance";
		default:
			return factionProgramEffect(type, quote.targetLevel);
	}
}
}
