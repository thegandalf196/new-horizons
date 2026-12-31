/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "queries/HeroLevelUpOffer.h"
#include "CGameHandler.h"
#include "../lib/callback/GameRandomizer.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/networkPacks/PacksForClient.h"
#include <algorithm>

namespace
{
void drawOffer(CGameHandler & handler, const CGHeroInstance * hero, HeroLevelUp & offer)
{
	handler.randomizer->withHeroOfferSeed(hero, offer.offerSeed, [&]()
	{
		newHorizonsLevelUp::prepareChoices(handler, hero, offer);
	});
	offer.optionalRerollAvailable = newHorizonsHeroes::quickStudyRerollInterval(hero->getPerkState().getRules())
		&& newHorizonsLevelUp::mayExchangeOffer(*hero)
		&& (!newHorizonsLevelUp::rerollCandidates(handler, *hero, offer, 0).empty()
			|| !newHorizonsLevelUp::rerollCandidates(handler, *hero, offer, 1).empty());
}

HeroLevelUp levelOffer(const CGHeroInstance & hero, const GainedHeroLevel & gained)
{
	HeroLevelUp offer;
	offer.player = hero.getOwner();
	offer.heroId = hero.id;
	offer.primskill = gained.primary;
	offer.primaryGains = gained.gains;
	offer.reachedLevel = gained.level;
	offer.offerSeed = gained.offerSeed;
	return offer;
}
}

GainedHeroLevel newHorizonsLevelUp::gainAttributes(CGameHandler & handler, const CGHeroInstance * hero)
{
	logGlobal->trace("%s got level %d", hero->getNameTextID(), hero->level);
	auto gains = handler.randomizer->rollPrimarySkillsForLevelup(hero);
	const auto primarySkill = PrimarySkill(std::distance(gains.begin(), std::max_element(gains.begin(), gains.end())));
	for(int i = 0; i < GameConstants::PRIMARY_SKILLS; ++i)
	{
		const auto before = hero->getBasePrimarySkillValue(PrimarySkill(i));
		if(gains[i])
		{
			SetPrimarySkill sps;
			sps.id = hero->id;
			sps.which = PrimarySkill(i);
			sps.mode = ChangeValueMode::RELATIVE;
			sps.val = gains[i];
			handler.sendAndApply(sps);
		}
		gains[i] = hero->getBasePrimarySkillValue(PrimarySkill(i)) - before;
	}
	GainedHeroLevel gained;
	gained.level = static_cast<int32_t>(hero->level) + 1;
	gained.primary = primarySkill;
	gained.gains = gains;
	gained.offerSeed = handler.randomizer->heroLevelSeed(heroLevelDraws::Kind::SKILL_OFFER, hero, gained.level);
	return gained;
}

HeroLevelUp newHorizonsLevelUp::prepareLevelUp(CGameHandler & handler, const CGHeroInstance * hero)
{
	const bool artilleryExpert = hero->getSecSkillLevel(SecondarySkill::ARTILLERY) == MasteryLevel::EXPERT;
	const bool logisticsExpert = hero->getSecSkillLevel(SecondarySkill::LOGISTICS) == MasteryLevel::EXPERT
		&& hero->getMasteryState().rules.masteryOptions(SecondarySkill::LOGISTICS).has_value();
	auto offer = levelOffer(*hero, gainAttributes(handler, hero));
	offer.artilleryExpertBeforeGain = artilleryExpert;
	offer.logisticsExpertBeforeGain = logisticsExpert;
	drawOffer(handler, hero, offer);
	return offer;
}

HeroLevelUp newHorizonsLevelUp::prepareWaitingLevel(CGameHandler & handler, const CGHeroInstance * hero, const GainedHeroLevel & gained)
{
	auto offer = levelOffer(*hero, gained);
	offer.restoredOffer = true;
	drawOffer(handler, hero, offer);
	return offer;
}
