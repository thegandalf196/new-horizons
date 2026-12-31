/*
 * HeroLevelUpOffer.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later
 */
#pragma once
#include "../../lib/entities/hero/HeroChoices.h"
#include <set>

class CGameHandler;
class CGHeroInstance;
struct HeroLevelUp;
namespace newHorizonsHeroes { struct FourOfferProgressionOffer; }

namespace newHorizonsLevelUp
{
/// Options at or below this value ask for another Skill instead: one value for each card.
constexpr int32_t REROLL_REPLY = -2;
constexpr int32_t rerollReply(size_t skillIndex) { return REROLL_REPLY - static_cast<int32_t>(skillIndex); }

/// Applies the attributes of the hero's next level and fixes what the level will offer.
GainedHeroLevel gainAttributes(CGameHandler & handler, const CGHeroInstance * hero);
HeroLevelUp prepareLevelUp(CGameHandler & handler, const CGHeroInstance * hero);
/// Opens a level that was gained earlier. The same hero and level always give the same offer.
HeroLevelUp prepareWaitingLevel(CGameHandler & handler, const CGHeroInstance * hero, const GainedHeroLevel & gained);
/// The hero's open choice as the pack that carries it.
HeroLevelUp currentOffer(const CGHeroInstance & hero);
void prepareChoices(CGameHandler & handler, const CGHeroInstance * hero, HeroLevelUp & offer);

bool isValidOption(const CGameHandler & handler, const CGHeroInstance & hero, int32_t option);
std::set<SecondarySkill> rerollCandidates(const CGameHandler & handler, const CGHeroInstance & hero,
	const HeroLevelUp & offer, size_t skillIndex);
/// Quick Study, or an item that does the same.
bool mayExchangeOffer(const CGHeroInstance & hero);
bool canReroll(const CGameHandler & handler, const CGHeroInstance & hero);

bool admitExternalSkillRank(const CGHeroInstance & hero, SecondarySkill skill, int targetRank);
void completeSkillRank(CGameHandler & handler, const CGHeroInstance * hero, SecondarySkill skill);
void applyFourOfferChoice(CGameHandler & handler, const CGHeroInstance * hero,
	const newHorizonsHeroes::FourOfferProgressionOffer & offer, int32_t reply);
void applyFirstFourOfferChoice(CGameHandler & handler, const CGHeroInstance * hero,
	const newHorizonsHeroes::FourOfferProgressionOffer & offer);
}
