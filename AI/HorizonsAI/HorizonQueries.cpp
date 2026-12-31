/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HorizonsAI.h"
#include "Artifacts.h"
#include "Reinforcements.h"
#include "RewardRows.h"
#include "../ChampionClassChoice.h"
#include "../CommandEnhancementChoice.h"
#include "../PerkChoice.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/ShooterRule.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/FightingTroops.h"
#include "../../lib/entities/hero/NewHorizonsMasteryEffects.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/mapObjects/army/CStackInstance.h"

namespace
{
struct HeroRole
{
	const CGHeroInstance & hero;
	bool resident, caster;
	double ranged;
	double command; ///< what a rank of Authority is worth beyond the usual

	explicit HeroRole(const CGHeroInstance & hero, const horizons::MatchPlan * match)
		: hero(hero), resident(newHorizonsEstates::stewardedTown(hero) || hero.isGarrisoned())
		, caster(hero.hasSpellbook() && hero.getHeroClass()->isMagicHero()), ranged(0)
		, command(match && horizons::commandCapacity(hero) ? horizons::adventureSettings().tournament.authorityWorth : 0)
	{
		double total = 0;
		for(const auto & [slot,count] : newHorizonsHeroes::fightingTroops(hero))
		{
			const auto * stack = hero.getStackPtr(slot);
			const auto value = static_cast<double>(CCreatureSet::strengthOf(*stack,count,0));
			total += value;
			if(battle::shoots(*stack)) ranged += value;
		}
		ranged /= std::max(1.0,total);
	}

	double skillValue(SecondarySkill skill, std::string_view key) const
	{
		if(skill == SecondarySkill::NONE) return 0;
		const auto colon = key.find(':');
		if(colon != std::string_view::npos) key.remove_prefix(colon+1);
		// The saved specialty marker uses the original core skill ID even
		// when the learned skill belongs to the New Horizons rule set.
		SecondarySkill specialty = skill;
		if(key == "offense") specialty = SecondarySkill::OFFENCE;
		else if(key == "archery") specialty = SecondarySkill::ARCHERY;
		else if(key == "estates") specialty = SecondarySkill::ESTATES;
		else if(key == "armorer") specialty = SecondarySkill::ARMORER;
		else if(key == "logistics") specialty = SecondarySkill::LOGISTICS;
		double value = 2 + 0.5 * hero.getSecSkillLevel(skill)
			+ std::min(3.0,hero.getSkillSpecialtyCoreBonusPercent(specialty) / 10.0);
		// Under hard limits Leadership decides how much of the kingdom's army one hero can lead at all.
		if(key == "authority" || key.starts_with("authority.")) return value + (horizons::commandCapacity(hero) ? 4 : 1);
		if(key == "archery") return value + 4 * ranged;
		if(key == "offense" || key == "offence") return value + 3 * (1-ranged);
		if(key == "armorer" || key == "battlecraft") return value + 1.75;
		if(key == "logistics" || key == "pathfinding") return value + (resident ? 0 : 3);
		if(key == "recruitment" || key == "estates") return value + (resident ? 4 : 0.75);
		if(key == "navigation") return value + (hero.inBoat() ? 4 : 0);
		if(key.ends_with("Magic") || key == "wisdom" || key == "spellcraft" || key == "warcasting")
			return value + (caster ? 3 : hero.hasSpellbook() ? 1 : 0);
		return value;
	}

	double rankValue(SecondarySkill skill) const
	{
		const auto key = SecondarySkill::encode(skill.getNum());
		return skillValue(skill, key) + (key.ends_with("authority") ? command : 0);
	}

	double perkValue(const newHorizonsHeroes::PerkOfferCandidate & perk) const
	{
		const auto & parent = perk.selection.skillId;
		const std::string_view key = perk.selection.perkId;
		const auto skill = SecondarySkill(SecondarySkill::decode(parent));
		double value = skillValue(skill,parent) + 0.45 * perk.requiredRank;
		if(key.ends_with(".skirmisher") || key.ends_with(".pointBlankShot") || key.ends_with(".luckyAim"))
			value += 2 * ranged;
		if(key.ends_with(".forcedMarch") || key.ends_with(".scouting")) value += resident ? 0 : 1.5;
		if(key.ends_with(".navigation") || key.ends_with(".rapidEmbarkation")) value += hero.inBoat() ? 2 : -1;
		if(key.ends_with(".supervisor") || key.ends_with(".architect") || key.ends_with(".stewardship"))
			value += resident ? 2 : 0;
		if(newHorizonsHeroes::perkChoiceBlocksTierCompletion(hero.getPerkState(),perk,hero.getPerkSkillRank(parent)))
			value -= 3;
		return value;
	}
};
}

void HorizonsAI::reply(QueryID id, int answer, int fallback)
{
	if(id != QueryID::NONE)
		submit({id,answer,fallback});
}

bool HorizonsAI::submit(Answer answer)
{
	const int receipt = answer.kind == Answer::Kind::HERO_CHOICE
		? cb->chooseForHero(answer.hero,answer.query,answer.choice)
		: cb->selectionMade(answer.choice,answer.query);
	if(receipt < 0)
	{
		logAi->error("HorizonsAI player %s: answer %d to query %d could not be sent", playerID.toString(), answer.choice, answer.query.getNum());
		unresolved = answer;
		return false;
	}
	++answer.sends;
	pending.insert(receipt);
	answers[receipt] = answer;
	return true;
}

void HorizonsAI::heroChoicePending(const CGHeroInstance * hero)
{
	// During a battle nothing is sent; battleEnded() looks through the heroes.
	if(!inCombat)
		choices.ask(*this,*hero);
}

bool HorizonsAI::decideHeroChoices()
{
	for(const auto * hero : cb->getHeroesInfo())
		choices.ask(*this,*hero);
	return !pending.empty();
}

bool HorizonsAI::isOpenChoice(const Answer & answer) const
{
	const auto * hero = cb->getHero(answer.hero);
	return hero && hero->getOwner() == playerID && hero->getChoices().isCurrent(answer.query);
}

void HorizonsAI::choose(ObjectInstanceID hero, QueryID id, int option, int fallback)
{
	ledger.clear();
	submit({id,option,fallback,Answer::Kind::HERO_CHOICE,hero});
}

void HorizonsAI::answerUnresolved()
{
	if(!unresolved)
		return;
	auto retry = *std::exchange(unresolved, std::nullopt);
	retry.sends = 0;
	submit(retry);
}

void HorizonsAI::settleAnswer(Answer answer, bool accepted)
{
	if(accepted)
	{
		// The query that blocked EndTurn may be closed now, so EndTurn may be tried again.
		rejectedEndTurns = 0;
		if(unresolved && unresolved->query == answer.query)
			unresolved.reset();
		else
			answerUnresolved(); // The query just closed may have lain on top of it.
		return;
	}
	if(answer.kind == Answer::Kind::HERO_CHOICE && !isOpenChoice(answer))
	{
		logAi->debug("HorizonsAI player %s: choice %d is gone, nothing to answer", playerID.toString(), answer.query.getNum());
		return;
	}
	if(inCombat)
	{
		// An enemy attacked before the answer arrived. The battle lies on top of the query until it ends.
		answer.sends = 0;
		unresolved = answer;
		return;
	}
	logAi->warn("HorizonsAI player %s: the server refused answer %d to query %d (attempt %d)",
		playerID.toString(), answer.choice, answer.query.getNum(), answer.sends);
	if(answer.sends < maximumAnswerSends)
	{
		answer.choice = answer.fallback;
		if(submit(answer))
			return;
	}
	logAi->error("HorizonsAI player %s: query %d is still open after %d refused answers",
		playerID.toString(), answer.query.getNum(), answer.sends);
	unresolved = answer;
}

void HorizonsAI::heroGotMastery(const newHorizonsHeroes::MasteryOffer & offer, QueryID id)
{
	int choice = 0;
	try
	{
		if(const auto * hero = cb->getHero(offer.hero))
			choice = newHorizonsHeroes::chooseMasteryForArmy(offer,*hero,cb.get());
	}
	catch(const std::exception & error)
	{
		logAi->error("HorizonsAI player %s: Mastery choice failed (%s), taking the first", playerID.toString(), error.what());
	}
	choose(offer.hero,id,std::clamp(choice,0,2));
}

void HorizonsAI::heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID id)
{
	if(offer.player != playerID)
		return;
	int choice = 0;
	try
	{
		if(const auto * hero = cb->getHero(offer.hero))
			choice = commandAI::chooseEnhancement(offer,*hero);
	}
	catch(const std::exception & error)
	{
		logAi->error("HorizonsAI player %s: Command enhancement choice failed (%s), taking the first", playerID.toString(), error.what());
	}
	const int last = std::max(0,static_cast<int>(offer.options.size()) - 1);
	choose(offer.hero,id,std::clamp(choice,0,last));
}

void HorizonsAI::heroGotChampionClass(const CGHeroInstance * hero, QueryID id)
{
	choose(hero->id, id, championClassAI::choose(*hero));
}

void HorizonsAI::heroGotLevel(const CGHeroInstance * hero, PrimarySkill, std::vector<SecondarySkill> & skills,
	const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID id)
{
	if(!hero) { reply(id,0); return; }
	const HeroRole role(*hero, strategy.match());
	int best = -1;
	double bestScore = -std::numeric_limits<double>::infinity();
	for(size_t i=0; i<skills.size(); ++i)
	{
		const auto score = role.rankValue(skills[i]);
		if(score > bestScore) { bestScore = score; best = static_cast<int>(i); }
	}
	for(size_t i=0; i<perks.size(); ++i)
	{
		if(!heroPerkAI::firstEligible(*hero,std::span{&perks[i],1u})) continue;
		const auto score = role.perkValue(perks[i]);
		if(score > bestScore) { bestScore = score; best = static_cast<int>(skills.size()+i); }
	}
	// An empty or wholly ineligible offer is closed with 0, the only reply the server accepts.
	choose(hero->id,id,std::max(0,best));
}

void HorizonsAI::heroGotFourOfferLevel(const CGHeroInstance * hero, PrimarySkill,
	const newHorizonsHeroes::FourOfferProgressionOffer & offer, QueryID id, bool, QueryID replaces, int)
{
	if(replaces >= 0) return;
	if(!hero) { reply(id,0); return; }
	const auto legal = newHorizonsHeroes::legalFourOfferReplies(offer,hero->getPerkState(),
		newHorizonsHeroes::fourOfferCandidates(*cb,*hero));
	const int first = legal.empty() ? 0 : legal.front();
	int best = first;
	double bestScore = -std::numeric_limits<double>::infinity();
	const HeroRole role(*hero, strategy.match());
	for(const int choice : legal)
	{
		const auto selection = newHorizonsHeroes::fourOfferSelection(offer,hero->getPerkState(),choice);
		if(!selection) continue;
		const auto score = selection->perk ? role.perkValue(*selection->perk)
			: role.rankValue(selection->skill);
		if(score > bestScore) { bestScore = score; best = choice; }
	}
	choose(hero->id,id,best,first);
}

void HorizonsAI::showBlockingDialog(const std::string &, const std::vector<Component> & components,
	QueryID id, int, bool selection, bool cancel, bool)
{
	if(selection)
	{
		const auto * hero = movingHero != ObjectInstanceID::NONE ? cb->getHero(movingHero) : nullptr;
		reply(id, horizons::chooseReward(components, hero ? strategy.experienceWorth(*hero) : 0, horizons::adventureSettings().heroes.goldWorth));
		return;
	}
	if(const auto * hero = movingHero != ObjectInstanceID::NONE ? cb->getHero(movingHero) : nullptr)
		for(const auto & component : components)
			if(component.type == ComponentType::SEC_SKILL)
			{
				const auto skill = component.subType.as<SecondarySkill>();
				const auto rank = hero->getSecSkillLevel(skill);
				reply(id,rank ? rank < MasteryLevel::EXPERT : hero->canLearnSkill(skill));
				return;
			}
	reply(id,cancel && !refusesJoiners(components) ? 1 : 0);
}

bool HorizonsAI::refusesJoiners(const std::vector<Component> & components) const
{
	const auto * hero = movingHero != ObjectInstanceID::NONE ? cb->getHero(movingHero) : nullptr;
	const auto joiners = std::ranges::find(components, ComponentType::CREATURE, &Component::type);
	const bool paid = std::ranges::any_of(components, [](const Component & component)
		{ return component.type == ComponentType::RESOURCE && component.value.value_or(0) > 0; });
	return hero && paid && joiners != components.end()
		&& !horizons::hasRoomForPaidJoiners(*hero, joiners->subType.as<CreatureID>(), joiners->value.value_or(0));
}

void HorizonsAI::showMapObjectSelectDialog(QueryID id, const Component &, const MetaString &, const MetaString &,
	const std::vector<ObjectInstanceID> & objects)
{
	if(route && vstd::contains(objects,route->objective.object)) reply(id,route->objective.object.getNum());
	else reply(id,objects.empty() ? -1 : objects.front().getNum());
}

void HorizonsAI::showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel,
	TTeleportExitsList exits, bool impassable, QueryID id)
{
	if(impassable && hero)
		campaigns[hero->id].impassable.insert(channel);
	int choice = -1;
	if(!impassable && route && route->teleportExit)
		for(size_t i=0; i<exits.size(); ++i)
			if(exits[i].second == *route->teleportExit) { choice = static_cast<int>(i); break; }
	reply(id,choice);
}

std::optional<BattleAction> HorizonsAI::makeSurrenderRetreatDecision(const BattleID &, const BattleStateInfoForRetreat &)
{
	return std::nullopt;
}

void HorizonsAI::heroExchangeStarted(ObjectInstanceID left, ObjectInstanceID right, QueryID id)
{
	const auto * courier = movingHero != ObjectInstanceID::NONE ? cb->getHero(movingHero) : nullptr;
	const auto * receiver = movingHero == left ? cb->getHero(right) : cb->getHero(left);
	if(route && courier && receiver && receiver->id == route->objective.object && (left == movingHero || right == movingHero))
	{
		const auto purpose = pooling ? horizons::Handover::POOLING : horizons::Handover::COURIER;
		if(const auto delivery = horizons::planDelivery(*courier,*receiver,cb->getCalendar().getCurrentDay(),std::nullopt,purpose))
		{
			// BulkMoveArmy returns a status. The queued dialog reply below
			// is the FIFO barrier for both the transfer and the visit.
			cb->bulkMoveArmy(courier->id,receiver->id,delivery->keep);
			// The stronger army may reach what it could not before: everyone looks again today.
			if(pooling) resting.clear();
		}
		const bool back = strategy.commands(*courier) && !strategy.commands(*receiver);
		horizons::equip(*cb, back ? *courier : *receiver, back ? receiver : courier);
	}
	reply(id,0);
}

void HorizonsAI::showRecruitmentDialog(const CGDwelling * dwelling,const CArmedInstance * army,int level,QueryID id)
{
	if(dwelling && army) horizons::recruitAt(*cb,*dwelling,*army,townAttempts,level);
	reply(id,0);
}
