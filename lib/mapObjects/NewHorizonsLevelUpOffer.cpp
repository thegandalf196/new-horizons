/*
 * NewHorizonsLevelUpOffer.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later
 */
#include "StdInc.h"
#include "NewHorizonsLevelUpOffer.h"
#include "CGHeroInstance.h"
#include "../networkPacks/PacksForClient.h"

namespace
{
void applyLevelUpContent(CGHeroInstance * hero, const HeroLevelUp & pack);

GainedHeroLevel gainedLevel(const HeroLevelUp & pack)
{
	GainedHeroLevel result;
	result.level = pack.reachedLevel;
	result.primary = pack.primskill;
	result.gains = pack.primaryGains;
	result.offerSeed = pack.offerSeed;
	return result;
}
}

void newHorizonsHeroes::applyLevelUpOffer(CGHeroInstance * hero, const HeroLevelUp & pack)
{
	if(!hero)
		throw std::runtime_error("Level-up offer for a missing hero");
	auto & choices = hero->accessChoices();
	const bool replacement = pack.replacesQueryID != QueryID::NONE;
	const bool perkChoice = pack.perkOnly
		|| (!usesFourOfferProgression(hero->getPerkState().getRules()) && pack.skills.empty() && !pack.perks.empty());
	if(replacement ? !choices.isCurrent(pack.replacesQueryID) : choices.current.has_value())
		throw std::runtime_error("Level-up offer does not follow the hero's open choice");
	if(!replacement && !pack.restoredOffer && !perkChoice && !choices.levels.empty())
		throw std::runtime_error("Level-up offer overtakes levels that wait already");
	const bool opensQueued = !replacement && !perkChoice && pack.restoredOffer && !choices.levels.empty();
	const bool beginsLevel = !replacement && !perkChoice && (!pack.restoredOffer || opensQueued);
	if(beginsLevel && hero->hasPendingCommandLevelEvent())
		throw std::runtime_error("Level-up offer before the Command progress of the previous level");
	if(opensQueued)
	{
		if(choices.levels.front() != gainedLevel(pack))
			throw std::runtime_error("Level-up offer does not open the oldest waiting level");
		choices.levels.erase(choices.levels.begin());
		hero->captureMasteryEligibility(static_cast<uint32_t>(pack.reachedLevel));
	}
	applyLevelUpContent(hero, pack);
	if(beginsLevel)
		hero->beginCommandLevelEvent();
	if(!pack.queryID.hasValue())
		return; // Nobody is asked: the simulation chooses for a hero without an owner.
	if(!replacement)
	{
		choices.current.emplace();
		choices.current->kind = perkChoice ? HeroChoiceKind::REQUIRED_PERK : HeroChoiceKind::ADVANCEMENT;
		choices.current->gained = gainedLevel(pack);
	}
	auto & current = *choices.current;
	current.id = pack.queryID;
	current.skills = pack.skills;
	current.perks = pack.perks;
	current.perkOfferSeed = pack.perkOfferSeed;
	current.fourOffers = pack.fourOffers;
	current.rerollAvailable = pack.optionalRerollAvailable;
	if(replacement)
		current.answer.reset();
}

void newHorizonsHeroes::applyGainedLevel(CGHeroInstance * hero, const GainedHeroLevel & gained)
{
	if(!hero || !hero->getChoices().current || gained.level != static_cast<int32_t>(hero->level) + 1)
		throw std::runtime_error("Waiting level without an earlier open choice");
	hero->levelUp(gained.gains);
	hero->accessChoices().levels.push_back(gained);
}

void newHorizonsHeroes::applyChoiceUpdate(CGHeroInstance * hero, const HeroChoiceUpdate & pack)
{
	if(!hero)
		throw std::runtime_error("Choice update for a missing hero");
	auto & choices = hero->accessChoices();
	if(pack.action == HeroChoiceUpdate::Action::OWED_PERKS)
	{
		choices.owedPerks = pack.owedPerks;
		return;
	}
	if(!choices.current || (pack.action != HeroChoiceUpdate::Action::RENUMBERED && choices.current->id != pack.id))
		throw std::runtime_error("Choice update does not name the hero's open choice");
	switch(pack.action)
	{
	case HeroChoiceUpdate::Action::RESOLVED:
		choices.current.reset();
		break;
	case HeroChoiceUpdate::Action::POSTPONED:
		choices.current->postponed = true;
		break;
	case HeroChoiceUpdate::Action::ANSWERED:
		choices.current->answer = pack.answer;
		break;
	case HeroChoiceUpdate::Action::RENUMBERED:
		choices.current->id = pack.id;
		break;
	default:
		throw std::runtime_error("Unknown hero choice update");
	}
}

void newHorizonsHeroes::openDerivedChoice(CGHeroInstance * hero, HeroChoiceKind kind, QueryID id, std::vector<ui32> commanderSkills)
{
	if(!hero)
		throw std::runtime_error("Choice for a missing hero");
	auto & current = hero->accessChoices().current;
	if(current && (current->kind != kind || current->id != id))
		throw std::runtime_error("Another choice of this hero is still open");
	if(!id.hasValue())
		return;
	if(!current)
		current.emplace();
	current->id = id;
	current->kind = kind;
	current->gained.level = hero->openedLevel();
	current->commanderSkills = std::move(commanderSkills);
}

namespace
{
using namespace newHorizonsHeroes;

void applyLevelUpContent(CGHeroInstance * hero, const HeroLevelUp & pack)
{
	if(applyCapturedLevelUpOffer(*hero, pack)) return;
	if(!pack.perks.empty() || pack.perkOfferSeed != 0)
	{
		if(pack.perkOfferSeed < 0 || !newHorizonsHeroes::usesPerkRules(hero->getPerkState().getRules()))
			throw std::runtime_error("Invalid New Horizons perk offer envelope");
		const size_t maxSkills = static_cast<size_t>(hero->getPerkState().getRules()["maxSkillChoices"].Integer());
		const size_t maxPerks = static_cast<size_t>(hero->getPerkState().getRules()["maxPerkChoices"].Integer());
		if(pack.skills.size() > maxSkills || pack.perks.size() > maxPerks)
			throw std::runtime_error("Oversized New Horizons level-up offer");
		const auto expected = hero->getPerkState().prepareOffer([hero](const std::string & skillId)
		{
			return hero->getPerkSkillRank(skillId);
		}, static_cast<uint64_t>(pack.perkOfferSeed), hero->getPerkOfferWeightContext());
		if(expected != pack.perks)
			throw std::runtime_error("Forged New Horizons level-up perk offer");
	}
	if(pack.replacesQueryID != QueryID::NONE)
	{
		const bool confirmation = pack.queryID == pack.replacesQueryID;
		if((!pack.restoredOffer && !newHorizonsHeroes::quickStudyRerollInterval(hero->getPerkState().getRules()))
			|| pack.heroId != hero->id || pack.player != hero->getOwner() || pack.queryID < 0
			|| pack.reachedLevel != hero->openedLevel()
			|| (!confirmation && !pack.restoredOffer && pack.optionalRerollAvailable))
			throw std::runtime_error("Invalid optional Quick Study replacement");
		// Same-ID confirmation and fresh-ID replacement both retain the existing gain.
		return;
	}
	if(pack.restoredOffer)
	{
		if(pack.reachedLevel != hero->openedLevel())
			throw std::runtime_error("Waiting level-up offer does not match the hero level");
		return;
	}
	if(pack.reachedLevel != hero->level + 1)
		throw std::runtime_error("Invalid optional Quick Study reached level");
	hero->captureMasteryEligibility(hero->level + 1, pack.artilleryExpertBeforeGain, pack.logisticsExpertBeforeGain);
	hero->levelUp(pack.primaryGains);
}
}
