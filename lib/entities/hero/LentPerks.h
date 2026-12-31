/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CompiledPerkCatalogue.h"
#include "NewHorizonsPerkTypes.h"
#include "../../bonuses/Bonus.h"

class CGHeroInstance;

/// Perks that a worn item lends to the hero. They work like chosen perks as long as the hero has the
/// Skill at the rank that the perk needs. They take no place among the chosen ones and count for no tier.
namespace newHorizonsLentPerks
{
/// Whether an item lends this perk now. The rank of the Skill is not checked here.
DLL_LINKAGE bool lends(const CGHeroInstance & hero, const newHorizonsHeroes::PerkId & perk);
DLL_LINKAGE bool lends(const CGHeroInstance & hero, const std::string & perkId);
/// The perks of this Skill that work now only because an item lends them.
DLL_LINKAGE std::vector<std::string> workingOf(const CGHeroInstance & hero, const std::string & skillId);
/// The bonuses that lent perks give. Only the bonuses of chosen perks are on the hero itself.
DLL_LINKAGE int bonusValue(const CGHeroInstance & hero, BonusType type, const BonusSubtypeID & subtype);
/// The item that lends this perk now, or none.
DLL_LINKAGE ArtifactID lendingItem(const CGHeroInstance & hero, const std::string & perkId);

/// Whether a worn item lets the hero choose a perk, and the hero has not yet chosen one this week.
DLL_LINKAGE bool mayChoose(const CGHeroInstance & hero);
/// The perks that the hero may choose now, the most useful for most heroes first: Basic perks for battle
/// that the hero does not have, of Skills at Expert rank.
DLL_LINKAGE std::vector<newHorizonsHeroes::PerkSelection> choices(const CGHeroInstance & hero);
DLL_LINKAGE bool isChoice(const CGHeroInstance & hero, const std::string & perkId);
/// The item that lets the hero choose.
DLL_LINKAGE ArtifactID choosingItem(const CGHeroInstance & hero);

/// Where the chosen perk and the marker of this week's choice are kept on the hero.
DLL_LINKAGE BonusSourceID chosenSource();
DLL_LINKAGE Bonus chosenPerk(const std::string & perkId);
DLL_LINKAGE Bonus choiceSpent();
}
