/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsDungeonAdventureSpecialties.h"
#include "NewHorizonsDungeonSpecialties.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../mapObjects/NewHorizonsEstatesPolicy.h"
#include "../../texts/MetaString.h"
namespace newHorizonsHeroes
{
ResourceSet goldSnifferBonus(const ResourceSet & base, const CGHeroInstance * hero, std::optional<Obj> source)
{
	ResourceSet bonus;
	if(!source || (*source != Obj::WATER_WHEEL && *source != Obj::MYSTICAL_GARDEN && *source != Obj::WINDMILL))
		return bonus;
	const auto * rules = dungeonRules(hero, "core:damacon");
	if(!rules || !rules->goldSniffer)
		return bonus;
	const auto & row = *rules->goldSniffer;
	const auto effective = newHorizonsEstates::visitReward(base, hero);
	const int level = std::max(1, static_cast<int>(hero->level));
	const int64_t basisPoints = std::min<int64_t>(int64_t{row.maximumGoldBonusPercent} * 100,
		int64_t{row.goldBonusPercent} * 100 + int64_t{row.goldBonusBasisPointsPerLevel} * (level - 1));
	for(size_t resource = 0; resource < base.size(); ++resource)
	{
		if(base[resource] <= 0)
			continue;
		const int64_t amount = GameResID(resource) == GameResID::GOLD
			? int64_t{base[resource]} * basisPoints / 100000 * 10
			: int64_t{row.otherResources} + level / row.levelsPerAdditionalResource;
		bonus[resource] = static_cast<TResource>(std::min<int64_t>(amount,
			std::max<int64_t>(0, GameConstants::PLAYER_RESOURCES_CAP - effective[resource])));
	}
	return bonus;
}

void appendGoldSnifferBonus(MetaString & text, const ResourceSet & bonus)
{
	if(bonus.empty())
		return;
	text.appendEOL();
	text.appendTextID("new-horizons.dungeon.goldSniffer.bonus");
	for(size_t resource = 0; resource < bonus.size(); ++resource)
		if(bonus[resource] > 0)
		{
			text.appendEOL();
			text.appendRawString("%d %s");
			text.replaceNumber(bonus[resource]);
			text.replaceName(GameResID(resource));
		}
}

int siegeSapperDefenseIgnorePercent(const CGHeroInstance * hero, int existingIgnore)
{
	const auto * rules = dungeonRules(hero, "core:arlach");
	if(!rules || !rules->siegeSapper)
		return existingIgnore;
	const auto & row = *rules->siegeSapper;
	return std::min(row.maximumCombinedDefenseIgnorePercent,
		existingIgnore + row.defenseIgnorePercent.at(std::max(1, static_cast<int>(hero->level))));
}

int siegeSapperStructuralDamagePercent(const CGHeroInstance * hero)
{
	const auto * rules = dungeonRules(hero, "core:arlach");
	if(!rules || !rules->siegeSapper)
		return 0;
	const auto & row = *rules->siegeSapper;
	return row.structuralDamagePercent.at(std::max(1, static_cast<int>(hero->level)));
}
}
