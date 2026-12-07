/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorExpansionEffects.h"
#include "GovernorProjectUI.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"

namespace governorProjectUI
{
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
			return std::nullopt;
	}
}
}
