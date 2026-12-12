/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HorizonsAI.h"
#include "Reinforcements.h"
#include "../CommandEnhancementChoice.h"
#include "../PerkChoice.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/NewHorizonsMasteryEffects.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/networkPacks/Component.h"

namespace
{
struct HeroRole
{
	const CGHeroInstance & hero;
	bool resident, caster;
	double ranged;

	explicit HeroRole(const CGHeroInstance & hero)
		: hero(hero), resident(newHorizonsEstates::stewardedTown(hero) || hero.isGarrisoned())
		, caster(hero.hasSpellbook() && hero.getHeroClass()->isMagicHero()), ranged(0)
	{
		double total = 0;
		for(const auto & [slot,stack] : hero.Slots())
		{
			const double value = stack->getPower();
			total += value;
			if(stack->hasBonusOfType(BonusType::SHOOTER)) ranged += value;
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

void HorizonsAI::reply(QueryID id, int answer)
{
	if(id != QueryID::NONE)
	{
		const int receipt = cb->selectionMade(answer,id);
		if(receipt >= 0) pending.insert(receipt);
	}
}

void HorizonsAI::heroGotMastery(const newHorizonsHeroes::MasteryOffer & offer, QueryID id)
{
	if(const auto * hero = cb->getHero(offer.hero))
	{
		const auto receipt = cb->chooseHeroMastery(offer.hero,id,offer.sequence,newHorizonsHeroes::chooseMasteryForArmy(offer,*hero,cb.get()));
		if(receipt >= 0) pending.insert(receipt);
	}
}

void HorizonsAI::heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID id)
{
	if(const auto * hero = cb->getHero(offer.hero); hero && offer.player == playerID)
	{
		const auto receipt = cb->chooseCommandEnhancement(offer.hero,id,offer.milestone,commandAI::chooseEnhancement(offer,*hero));
		if(receipt >= 0) pending.insert(receipt);
	}
}

void HorizonsAI::heroGotLevel(const CGHeroInstance * hero, PrimarySkill, std::vector<SecondarySkill> & skills,
	const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID id)
{
	if(!hero) { reply(id,0); return; }
	const HeroRole role(*hero);
	int best = -1;
	double bestScore = -std::numeric_limits<double>::infinity();
	for(size_t i=0; i<skills.size(); ++i)
	{
		const auto score = role.skillValue(skills[i],SecondarySkill::encode(skills[i].getNum()));
		if(score > bestScore) { bestScore = score; best = static_cast<int>(i); }
	}
	for(size_t i=0; i<perks.size(); ++i)
	{
		if(!heroPerkAI::firstEligible(*hero,std::span{&perks[i],1u})) continue;
		const auto score = role.perkValue(perks[i]);
		if(score > bestScore) { bestScore = score; best = static_cast<int>(skills.size()+i); }
	}
	reply(id,best);
}

void HorizonsAI::heroGotFourOfferLevel(const CGHeroInstance * hero, PrimarySkill,
	const newHorizonsHeroes::FourOfferProgressionOffer & offer, QueryID id, bool, QueryID replaces, int)
{
	if(!hero || replaces >= 0) return;
	const auto legal = newHorizonsHeroes::legalFourOfferReplies(offer,hero->getPerkState(),
		newHorizonsHeroes::fourOfferCandidates(*cb,*hero));
	int best = 0;
	double bestScore = -std::numeric_limits<double>::infinity();
	const HeroRole role(*hero);
	for(const int choice : legal)
	{
		const auto selection = newHorizonsHeroes::fourOfferSelection(offer,hero->getPerkState(),choice);
		if(!selection) continue;
		const auto score = selection->perk ? role.perkValue(*selection->perk)
			: role.skillValue(selection->skill,SecondarySkill::encode(selection->skill.getNum()));
		if(score > bestScore) { bestScore = score; best = choice; }
	}
	reply(id,best);
}

void HorizonsAI::showBlockingDialog(const std::string &, const std::vector<Component> & components,
	QueryID id, int, bool selection, bool cancel, bool)
{
	if(selection) { reply(id,components.empty() ? 0 : 1); return; }
	if(const auto * hero = movingHero != ObjectInstanceID::NONE ? cb->getHero(movingHero) : nullptr)
		for(const auto & component : components)
			if(component.type == ComponentType::SEC_SKILL)
			{
				const auto skill = component.subType.as<SecondarySkill>();
				const auto rank = hero->getSecSkillLevel(skill);
				reply(id,rank ? rank < MasteryLevel::EXPERT : hero->canLearnSkill(skill));
				return;
			}
	reply(id,cancel ? 1 : 0);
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
		if(const auto delivery = horizons::planDelivery(*courier,*receiver,cb->getCalendar().getCurrentDay()))
		{
			// BulkMoveArmy returns a status. The queued dialog reply below
			// is the FIFO barrier for both the transfer and the visit.
			cb->bulkMoveArmy(courier->id,receiver->id,delivery->keep);
		}
	}
	reply(id,0);
}

void HorizonsAI::showRecruitmentDialog(const CGDwelling * dwelling,const CArmedInstance * army,int level,QueryID id)
{
	if(dwelling && army) horizons::recruitAt(*cb,*dwelling,*army,townAttempts,level);
	reply(id,0);
}
