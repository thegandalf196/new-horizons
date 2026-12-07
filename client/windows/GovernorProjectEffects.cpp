/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectEffects.h"
#include "GovernorProjectUI.h"
#include "GovernorExpansionEffects.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/mapObjects/MiscObjects.h"

namespace governorProjectUI
{
namespace
{
std::string growthEffect(const newHorizonsGovernors::ProjectQuote & quote, const char * creatures)
{
	int growth = 0;
	for(const auto & entry : quote.weeklyGrowthIncrease)
		growth += entry.second;
	return "+" + std::to_string(growth) + " base " + creatures + "/week";
}
}

std::string shortProjectEffect(newHorizonsGovernors::ProjectType type,
	const newHorizonsGovernors::ProjectQuote & quote, const CGObjectInstance * target)
{
	if(auto expansion = expansionProjectEffect(type, quote, target)) return *expansion;
	using newHorizonsGovernors::ProjectType;
	switch(type)
	{
		case ProjectType::JURISDICTION:
			return "+" + std::to_string(quote.jurisdictionRadiusIncrease) + " tile radius";
		case ProjectType::MINE:
			if(const auto * mine = dynamic_cast<const CGMine *>(target))
			{
				const auto income = newHorizonsGovernors::mineIncomeWithAdditionalOutput(*mine,
					quote.dailyIncomeIncrease[mine->producedResource]);
				return "Output " + mineIncomeText(*mine, income[mine->producedResource]);
			}
			return "Improves daily mine output";
		case ProjectType::PASTURES:
		case ProjectType::FISHERY:
			return quote.dailyIncomeIncrease[GameResID::GOLD] == 0
				? "No extra Gold at current coverage" : "+" + costText(quote.dailyIncomeIncrease) + "/day";
		case ProjectType::STORMCLOUDS:
			return "Siege Spell Power and Sulfur";
		case ProjectType::DWELLING:
			return growthEffect(quote, "growth");
		case ProjectType::FORTIFICATIONS:
			return "+" + std::to_string(quote.fortificationHpIncrease) + " wall and gate HP";
		case ProjectType::SPELL_RESEARCH:
			return "Adds this spell to the Guild";
		case ProjectType::MINE_GUARDS:
			return "+" + std::to_string(quote.mineGuardsIncrease) + " protected Rogues";
		case ProjectType::GUARD_PROGRAM:
			return "Rogue capacity " + std::to_string(quote.nextCapacity);
		case ProjectType::RESEARCH_PROGRAM:
		case ProjectType::LIBRARY_OBSERVATORY:
			return "Faster spell research";
		case ProjectType::CISTERNS:
			if(const auto * town = dynamic_cast<const CGTownInstance *>(target))
				if(newHorizonsGovernors::terrainProvisioningEnabled(*town->cb))
					return "Buffer refill up to " + std::to_string(quote.nextCapacity);
			return "+" + std::to_string(quote.manaRecoveryIncrease) + " normal mana/dawn";
		case ProjectType::FOUNDRY:
			return "+" + std::to_string(quote.cartStoresPerWeekIncrease) + " shared Cart Stores/week";
		case ProjectType::DESERT_WAYSTATIONS:
			return "Faster Caravans on Sand";
		case ProjectType::STONE_QUARRY:
			return "-" + std::to_string(quote.constructionOreDiscountIncrease) + " Ore/building order";
		case ProjectType::SNOW_ROADS:
			return "Faster Caravans on Snow";
		case ProjectType::SALT_THE_EARTH:
			return "Salt " + std::to_string(quote.eligibleTiles) + (quote.eligibleTiles == 1 ? " fertile tile" : " fertile tiles");
		case ProjectType::LAND_RECLAMATION:
			return "Restore " + std::to_string(quote.eligibleTiles) + (quote.eligibleTiles == 1 ? " salted tile" : " salted tiles");
		case ProjectType::SALTING_PROGRAM:
		case ProjectType::RECLAMATION_PROGRAM:
			return "Treat up to " + std::to_string(quote.nextCapacity) + (quote.nextCapacity == 1 ? " tile/order" : " tiles/order");
		case ProjectType::RELAY_STABLES:
			return "More Caravan movement";
		case ProjectType::MYSTIC_POND:
			return "More weekly Pond resources";
		case ProjectType::DEEP_PORTAL:
			return "More weekly Portal choices";
		case ProjectType::GATE_RELAY:
			return "Caravans through Castle Gates";
		case ProjectType::VISITING_FELLOWS:
			return "+1 scroll for purchase";
		case ProjectType::ARCANE_RESERVOIR:
			return "Larger weekly Buffer grant";
		case ProjectType::MESS_HALL:
			return growthEffect(quote, "Goblins");
		case ProjectType::CAPTAINS_QUARTERS:
			return growthEffect(quote, "Gnolls");
		case ProjectType::CHANGE_POND_FOCUS:
			return "Choose a resource focus";
		case ProjectType::CHANGE_LIBRARY_FOCUS:
			return "Choose a research school";
		case ProjectType::NONE:
			return {};
	}
	return {};
}
}
