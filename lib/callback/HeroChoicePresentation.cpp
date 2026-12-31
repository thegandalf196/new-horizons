/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroChoicePresentation.h"
#include "CGameInterface.h"
#include "../entities/hero/NewHorizonsCommandOffer.h"
#include "../entities/hero/NewHorizonsFourOfferProgression.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/army/CCommanderInstance.h"

bool canAnswerHeroChoice(const CGHeroInstance & hero)
{
	const auto & current = hero.getChoices().current;
	return current && current->id.hasValue() && !current->answer;
}

void presentHeroChoice(CGameInterface & receiver, const CGHeroInstance & hero)
{
	if(!canAnswerHeroChoice(hero))
		return;
	const auto choice = *hero.getChoices().current;
	switch(choice.kind)
	{
	case HeroChoiceKind::ADVANCEMENT:
	case HeroChoiceKind::REQUIRED_PERK:
		if(newHorizonsHeroes::usesFourOfferProgression(hero.getPerkState().getRules()))
			receiver.heroGotFourOfferLevel(&hero, choice.gained.primary, choice.fourOffers, choice.id,
				choice.rerollAvailable, QueryID::NONE, choice.gained.level);
		else
		{
			auto skills = choice.skills;
			receiver.heroGotLevelWithReroll(&hero, choice.gained.primary, skills, choice.perks, choice.id,
				choice.rerollAvailable, QueryID::NONE, choice.gained.level);
		}
		break;
	case HeroChoiceKind::MASTERY:
		if(const auto offer = hero.getMasteryState().pending)
			receiver.heroGotMastery(*offer, choice.id);
		break;
	case HeroChoiceKind::COMMAND_ENHANCEMENT:
		if(const auto offer = newHorizonsHeroes::prepareCommandEnhancementOffer(hero.id, hero.getOwner(),
			hero.getCommandState(), hero.getArmyCommandRules()))
			receiver.heroGotCommandEnhancement(*offer, choice.id);
		break;
	case HeroChoiceKind::CHAMPION_CLASS:
		receiver.heroGotChampionClass(&hero, choice.id);
		break;
	case HeroChoiceKind::COMMANDER:
		if(const auto * commander = hero.getCommander())
			receiver.commanderGotLevel(commander, choice.commanderSkills, choice.id);
		break;
	}
}

bool HeroChoiceAsker::ask(CGameInterface & receiver, const CGHeroInstance & hero)
{
	if(!canAnswerHeroChoice(hero))
	{
		// An answer that waits for the end of a battle can still be returned unused.
		asked.erase(hero.id);
		return false;
	}
	const auto id = hero.getChoices().current->id;
	auto & last = asked[hero.id];
	if(last == id)
		return false;
	last = id;
	presentHeroChoice(receiver, hero);
	return true;
}
