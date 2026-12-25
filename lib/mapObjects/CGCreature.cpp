/*
 * CGCreature.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "../entities/hero/HardLeadershipAdmission.h"
#include "../entities/hero/NewHorizonsLeadership.h"
#include "CGCreature.h"
#include "CGHeroInstance.h"
#include "ItemDay.h"

#include "../texts/CGeneralTextHandler.h"
#include "../CConfigHandler.h"
#include "../IGameSettings.h"
#include "../bonuses/BonusParameters.h"
#include "../callback/IGameInfoCallback.h"
#include "../callback/IGameEventCallback.h"
#include "../callback/IGameRandomizer.h"
#include "../gameState/CGameState.h"
#include "../mapObjectConstructors/CObjectClassesHandler.h"
#include "../networkPacks/PacksForClient.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "../networkPacks/StackLocation.h"
#include "../serializer/JsonSerializeFormat.h"
#include "../entities/faction/CTownHandler.h"
#include "../entities/ResourceTypeHandler.h"
#include "../entities/creature/NewHorizonsMusterRules.h"

#include <limits>
#include <vstd/RNG.h>

namespace
{
constexpr const char * DIPLOMACY_ENVOY_PERK_ID = "new-horizons:diplomacy.envoy";
constexpr const char * DIPLOMACY_TRIBUTE_PERK_ID = "new-horizons:diplomacy.tribute";
constexpr ui32 DIPLOMACY_ENVOY_RANGE_SQUARED = 25;

bool canShowEnvoyDiplomacyInformation(const CGCreature & creature, const CGHeroInstance & hero)
{
	if(!hero.hasActivePerk(newHorizonsDiplomacy::SKILL_ID, DIPLOMACY_ENVOY_PERK_ID))
		return false;

	if(creature.tempOwner != PlayerColor::NEUTRAL && creature.tempOwner != PlayerColor::UNFLAGGABLE)
		return false;

	if(!creature.isVisibleFor(hero.getOwner()))
		return false;

	const auto creaturePosition = creature.anchorPos();
	const auto heroPosition = hero.visitablePos();
	return creaturePosition.z == heroPosition.z
		&& creaturePosition.dist2dSQ(heroPosition) <= DIPLOMACY_ENVOY_RANGE_SQUARED;
}

void appendEnvoyDiplomacyInformation(MetaString & text,
	const newHorizonsDiplomacy::Forecast & forecast)
{
	text.appendRawString("\n\nEnvoy: ");
	text.appendRawString(forecast.willing ? "willing to negotiate." : "not willing to negotiate.");

	if(forecast.active && !forecast.authoredFree)
	{
		text.appendRawString("\nDiplomacy threshold: up to ");
		text.appendRawString(std::to_string(forecast.thresholdPercent));
		text.appendRawString("% of your current Army Value.");
	}
	if(forecast.commonCause)
		text.appendRawString("\nCommon Cause counts same-faction neutral troops at half Army Value.");
	if(forecast.legendaryReputation)
		text.appendRawString("\nLegendary Reputation waives this offer's Gold once this calendar month, only upon actual troop admission.");
	if(forecast.recruitmentPact)
		text.appendRawString("\nRecruitment Pact treats this stack as having 15% lower Army Value for joining.");
	if(!forecast.eligible)
		text.appendRawString("\nThis neutral stack is not eligible to join through Diplomacy.");

	text.appendRawString("\nGold required if it joins: ");
	if(forecast.authoredFree || forecast.legendaryReputation)
		text.appendRawString("0");
	else if(forecast.normalGoldCostValid)
		text.appendRawString(std::to_string(forecast.goldCost()));
	else
		text.appendRawString("unavailable");
	text.appendRawString(" Gold.");
}

void appendNewHorizonsDiplomacyNotes(MetaString & text,
	const newHorizonsDiplomacy::Forecast & forecast, bool includeTransferWarning)
{
	if(forecast.active && !forecast.authoredFree)
	{
		text.appendRawString("\n\nDiplomacy threshold: up to ");
		text.appendRawString(std::to_string(forecast.thresholdPercent));
		text.appendRawString("% of your current Army Value.");
		if(forecast.commonCause)
			text.appendRawString(" Common Cause counts same-faction neutral troops at half Army Value.");
	}
	if(forecast.legendaryReputation)
		text.appendRawString("\nLegendary Reputation waives this offer's Gold once this calendar month, only upon actual troop admission.");
	if(forecast.recruitmentPact)
		text.appendRawString("\nRecruitment Pact treats this stack as having 15% lower Army Value for joining.");
	if(!forecast.eligible)
		text.appendRawString("\nThis neutral stack is not eligible to join.");
	else if(!forecast.willing)
		text.appendRawString("\nThis neutral stack does not meet the current Diplomacy threshold.");
	else if(forecast.authoredFree)
		text.appendRawString("\nThis map-authored Compliant stack joins without the Diplomacy threshold or Gold payment.");

	if(includeTransferWarning)
		text.appendRawString("\n\nWarning: creatures left behind when the army transfer window closes will be dismissed permanently.");
}

void showExpiredDiplomacyOffer(IGameEventCallback & gameEvents, const CGHeroInstance * hero)
{
	InfoWindow info;
	info.player = hero->tempOwner;
	info.text.appendRawString("This Diplomacy offer is no longer available.");
	info.type = EInfoWindowMode::MODAL;
	gameEvents.showInfoDialog(&info);
}

void updateDiplomacyWeeklyState(IGameEventCallback & gameEvents, const CGHeroInstance & hero,
	int32_t peacemakerLastWeek, ObjectInstanceID pacifiedCreatureId, int32_t tributeLastWeek,
	int32_t pactExpiryDay)
{
	SetNewHorizonsDiplomacyState state;
	state.heroId = hero.id;
	state.peacemakerLastWeek = peacemakerLastWeek;
	state.pacifiedCreatureId = pacifiedCreatureId;
	state.tributeLastWeek = tributeLastWeek;
	state.pactExpiryDay = pactExpiryDay;
	gameEvents.sendAndApply(state);
}

void consumeRecruitmentPact(IGameEventCallback & gameEvents, const CGHeroInstance & hero)
{
	updateDiplomacyWeeklyState(gameEvents, hero, hero.getNewHorizonsPeacemakerLastWeek(),
		hero.getNewHorizonsPacifiedCreatureId(), hero.getNewHorizonsTributeLastWeek(), -1);
}
}

/// Whether the status bar, like the right-click text, names the numbers of an inspected army.
static constexpr bool HOVER_SHOWS_INSPECTED_NUMBERS = true;

MetaString CGCreature::getApproximateQuantityText() const
{
	if(stacks.empty())
	{
		//should not happen...
		logGlobal->error("Invalid stack at tile %s: subID=%d; id=%d", anchorPos().toString(), getCreature(), id.getNum());
		return MetaString::createFromRawString("INVALID_STACK");
	}

	MetaString ms;
	CCreature::CreatureQuantityId monsterQuantityId = stacks.begin()->second->getQuantityID();
	int quantityTextIndex = 172 + 3 * (int)monsterQuantityId;
	if(settings["gameTweaks"]["numericCreaturesQuantities"].Bool())
		ms.appendRawString(CCreature::getQuantityRangeStringForId(monsterQuantityId));
	else
		ms.appendLocalString(EMetaText::ARRAY_TXT, quantityTextIndex);
	ms.appendRawString(" ");
	ms.appendNamePlural(getCreatureID());

	return ms;
}

MetaString CGCreature::getExactQuantityText(const CGHeroInstance * hero) const
{
	const auto * creature = getCreature();
	const TQuantity total = getStackCount(SlotID(0));
	TQuantity upgraded = 0;
	if(hero)
	{
		const auto split = getBattleFormation(hero);
		if(split.upgradedStack)
			upgraded = split.stacks[*split.upgradedStack];
	}

	MetaString result;
	result.appendTextID("vcmi.neutralArmyWindow.troop");
	result.replaceNumber(total - upgraded);
	result.replaceName(creature->getId(), total - upgraded);
	if(upgraded > 0)
	{
		// With several possible upgrades the fight itself decides which one it is.
		const bool known = creature->upgrades.size() == 1;
		const CreatureID type = known ? *creature->upgrades.begin() : creature->getId();
		result.appendRawString(", ");
		result.appendTextID(known ? "vcmi.neutralArmyWindow.troop" : "vcmi.neutralArmyWindow.troopUpgraded");
		result.replaceNumber(upgraded);
		result.replaceName(type, upgraded);
	}
	return result;
}

MetaString CGCreature::getQuantityText(PlayerColor player, const CGHeroInstance * hero, bool showInspected) const
{
	if(showInspected && !stacks.empty() && inspectedBy.contains(player))
		return getExactQuantityText(hero);
	return getApproximateQuantityText();
}

MetaString CGCreature::getHoverText(PlayerColor player) const
{
	return getQuantityText(player, nullptr, HOVER_SHOWS_INSPECTED_NUMBERS);
}

MetaString CGCreature::getHoverText(const CGHeroInstance * hero) const
{
	if(hero->hasVisions(this, BonusCustomSubtype::visionsMonsters))
	{
		MetaString ms;
		ms.appendNumber(stacks.begin()->second->getCount());
		ms.appendRawString(" ");
		ms.appendName(getCreatureID(), stacks.begin()->second->getCount());
		return ms;
	}
	else
	{
		return getQuantityText(hero->tempOwner, hero, HOVER_SHOWS_INSPECTED_NUMBERS);
	}
}

MetaString CGCreature::getPopupText(const CGHeroInstance * hero) const
{
	MetaString hoverName;
	if(hero->hasVisions(this, BonusCustomSubtype::visionsMonsters))
	{
		MetaString ms;
		ms.append(getHoverText(hero));
		ms.appendRawString("\n\n");

		const auto forecast = getNewHorizonsDiplomacyForecast(*hero);
		int decision = takenAction(hero, true);

		if(forecast.usesNewHorizonsRules && forecast.willing && !forecast.authoredFree && !forecast.legendaryReputation)
		{
			ms.appendTextID("core.genrltxt.244");
			ms.replaceNumber(static_cast<int32_t>(forecast.normalGoldCost));
		}
		else switch (decision)
		{
		case FIGHT:
			ms.appendTextID("core.genrltxt.246");
			break;
		case FLEE:
			ms.appendTextID("core.genrltxt.245");
			break;
		case JOIN_FOR_FREE:
			ms.appendTextID("core.genrltxt.243");
			break;
		default: //decision = cost in gold
			ms.appendTextID("core.genrltxt.244");
			ms.replaceNumber(decision);
			break;
		}
		if(forecast.usesNewHorizonsRules)
			appendNewHorizonsDiplomacyNotes(ms, forecast, false);
		hoverName = ms;
	}
	else
	{
		hoverName = getQuantityText(hero->tempOwner, hero, true);
		if(canShowEnvoyDiplomacyInformation(*this, *hero))
		{
			const auto forecast = getNewHorizonsDiplomacyForecast(*hero);
			if(forecast.usesNewHorizonsRules)
				appendEnvoyDiplomacyInformation(hoverName, forecast);
		}
	}

	if (settings["general"]["enableUiEnhancements"].Bool())
	{
		hoverName.append(getMonsterLevelText());
		hoverName.appendTextID("vcmi.adventureMap.monsterThreat.title");

		int choice;
		uint64_t armyStrength = getArmyStrength();
		uint64_t heroStrength = hero->getTotalStrength();
		double ratio = static_cast<double>(armyStrength) / heroStrength;
		if (ratio < 0.1)  choice = 0;
		else if (ratio < 0.25) choice = 1;
		else if (ratio < 0.6)  choice = 2;
		else if (ratio < 0.9)  choice = 3;
		else if (ratio < 1.1)  choice = 4;
		else if (ratio < 1.3)  choice = 5;
		else if (ratio < 1.8)  choice = 6;
		else if (ratio < 2.5)  choice = 7;
		else if (ratio < 4)    choice = 8;
		else if (ratio < 8)    choice = 9;
		else if (ratio < 20)   choice = 10;
		else                   choice = 11;

		hoverName.appendTextID("vcmi.adventureMap.monsterThreat.levels", choice);
	}
	return hoverName;
}

MetaString CGCreature::getPopupText(PlayerColor player) const
{
	MetaString hoverName = getQuantityText(player, nullptr, true);
	if (settings["general"]["enableUiEnhancements"].Bool())
		hoverName.append(getMonsterLevelText());
	return hoverName;
}

std::vector<Component> CGCreature::getPopupComponents(PlayerColor player) const
{
	return {
		Component(ComponentType::CREATURE, getCreatureID())
	};
}

void CGCreature::onHeroVisit(IGameEventCallback & gameEvents, const CGHeroInstance * h) const
{
	//show message
	if(!message.empty())
	{
		InfoWindow iw;
		iw.player = h->tempOwner;
		iw.text = message;
		iw.type = EInfoWindowMode::MODAL;
		gameEvents.showInfoDialog(&iw);
	}
	
	const auto forecast = getNewHorizonsDiplomacyForecast(*h);
	const int action = takenAction(h);
	bool wasProtectedTarget = false;
	if(forecast.usesNewHorizonsRules)
	{
		const auto calendar = cb->getCalendar();
		const int32_t currentDay = calendar.getCurrentDay();
		const int week = newHorizonsMuster::absoluteWeek(currentDay, calendar.getDaysInWeek());
		const bool neutralContact = tempOwner == PlayerColor::NEUTRAL || tempOwner == PlayerColor::UNFLAGGABLE;
		const bool pactArmed = neutralContact && h->hasNewHorizonsRecruitmentPact(currentDay);
		wasProtectedTarget = passableFor(h);

		if(wasProtectedTarget)
		{
			// A direct visit is the player's deliberate attack. End passage for this
			// creature without refunding this week's Peacemaker use. A neutral
			// contact consumes any armed Recruitment Pact unless it opens the
			// joining offer whose response consumes the Pact.
			updateDiplomacyWeeklyState(gameEvents, *h, h->getNewHorizonsPeacemakerLastWeek(),
				ObjectInstanceID::NONE, h->getNewHorizonsTributeLastWeek(),
				pactArmed && !(forecast.willing && action >= JOIN_FOR_FREE)
					? -1 : h->getNewHorizonsRecruitmentPactExpiryDay());
		}
		else if(forecast.eligible && action == FIGHT
			&& h->mayPassNeutralArmies() && !h->hasSpentPassage(week))
		{
			GiveBonus spent(GiveBonus::ETarget::OBJECT, h->id, Bonus(BonusDuration::ONE_DAY,
				BonusType::PASSES_NEUTRAL_ARMY, BonusSource::OTHER, 0, BonusSourceID()));
			gameEvents.giveHeroBonus(&spent);
			updateDiplomacyWeeklyState(gameEvents, *h, week, id, h->getNewHorizonsTributeLastWeek(),
				pactArmed ? -1 : h->getNewHorizonsRecruitmentPactExpiryDay());

			InfoWindow info;
			info.player = h->tempOwner;
			info.text.appendRawString("Your hero may pass this neutral stack without combat for the rest of this week.");
			info.components.emplace_back(ComponentType::CREATURE, getCreatureID(), forecast.joiningAmount);
			info.type = EInfoWindowMode::MODAL;
			gameEvents.showInfoDialog(&info);
			return;
		}
		else if(!wasProtectedTarget && forecast.eligible && !forecast.willing && !forecast.authoredFree
			&& h->hasActivePerk(newHorizonsDiplomacy::SKILL_ID, DIPLOMACY_TRIBUTE_PERK_ID)
			&& !h->hasUsedNewHorizonsTribute(week)
			&& forecast.normalGoldCostValid && forecast.normalGoldCostFitsAction
			&& forecast.normalGoldCost >= 0
			&& static_cast<int64_t>(cb->getResource(h->tempOwner, EGameResID::GOLD)) >= forecast.normalGoldCost)
		{
			const auto creatureId = getCreatureID();
			const auto goldCost = static_cast<int32_t>(forecast.normalGoldCost);
			if(goldCost)
				gameEvents.giveResource(h->tempOwner, EGameResID::GOLD, -goldCost);

			updateDiplomacyWeeklyState(gameEvents, *h, h->getNewHorizonsPeacemakerLastWeek(),
				h->getNewHorizonsPacifiedCreatureId(), week,
				pactArmed ? -1 : h->getNewHorizonsRecruitmentPactExpiryDay());
			gameEvents.removeObject(this, h->getOwner());

			InfoWindow info;
			info.player = h->tempOwner;
			info.text.appendRawString("Tribute paid: ");
			info.text.appendRawString(std::to_string(forecast.normalGoldCost));
			info.text.appendRawString(" Gold. The neutral stack departs.");
			info.components.emplace_back(ComponentType::CREATURE, creatureId, forecast.joiningAmount);
			info.components.emplace_back(ComponentType::RESOURCE, GameResID(GameResID::GOLD), goldCost);
			info.type = EInfoWindowMode::MODAL;
			gameEvents.showInfoDialog(&info);
			return;
		}
		else if(pactArmed && !(forecast.willing && action >= JOIN_FOR_FREE))
		{
			// This is the next contacted neutral stack, but no join offer is pending.
			// Consume before combat/flee handling so its follow-up prompt cannot reuse it.
			consumeRecruitmentPact(gameEvents, *h);
		}
	}

	if(forecast.usesNewHorizonsRules && forecast.willing && action >= JOIN_FOR_FREE)
	{
		BlockingDialog ynd(true, false);
		ynd.player = h->tempOwner;
		ynd.components.emplace_back(ComponentType::CREATURE, getCreatureID(), forecast.joiningAmount);
		if(forecast.authoredFree || forecast.legendaryReputation)
		{
			ynd.text.appendTextID("core.advevent.86");
			ynd.text.replaceName(getCreatureID(), forecast.joiningAmount);
		}
		else
		{
			assert(forecast.normalGoldCostFitsAction);
			ynd.components.emplace_back(ComponentType::RESOURCE, GameResID(GameResID::GOLD),
				static_cast<int32_t>(forecast.normalGoldCost));
			ynd.text.appendTextID("core.advevent.90");
			ynd.text.replaceNumber(forecast.joiningAmount);
			ynd.text.replaceNumber(static_cast<int32_t>(forecast.normalGoldCost));
			ynd.text.replaceNamePlural(getCreature()->getId());
		}
		appendNewHorizonsDiplomacyNotes(ynd.text, forecast, true);
		gameEvents.showBlockingDialog(this, &ynd);
		return;
	}

	switch( action ) //decide what we do...
	{
	case FIGHT:
		fight(gameEvents, h);
		break;
	case FLEE:
		{
			flee(gameEvents, h);
			break;
		}
	case JOIN_FOR_FREE: //join for free
		{
			BlockingDialog ynd(true,false);
			ynd.player = h->tempOwner;
			ynd.text.appendTextID("core.advevent.86");
			ynd.text.replaceName(getCreatureID(), getJoiningAmount());
			gameEvents.showBlockingDialog(this, &ynd);
			break;
		}
	default: //join for gold
		{
			assert(action > 0);

			//ask if player agrees to pay gold
			BlockingDialog ynd(true,false);
			ynd.player = h->tempOwner;
			ynd.components.emplace_back(ComponentType::RESOURCE, GameResID(GameResID::GOLD), action);
			ynd.text.appendTextID("core.advevent.90");
			ynd.text.replaceNumber(getJoiningAmount());
			ynd.text.replaceNumber(action);
			ynd.text.replaceNamePlural(getCreature()->getId());
			gameEvents.showBlockingDialog(this, &ynd);
			break;
		}
	}
}

CreatureID CGCreature::getCreatureID() const
{
	return CreatureID(getObjTypeIndex().getNum());
}

const CCreature * CGCreature::getCreature() const
{
	return getCreatureID().toCreature();
}

TQuantity CGCreature::getJoiningAmount() const
{
	return std::max(static_cast<int64_t>(1), getStackCount(SlotID(0)) * cb->getSettings().getInteger(EGameSettings::CREATURES_JOINING_PERCENTAGE) / 100);
}

newHorizonsDiplomacy::Forecast CGCreature::getNewHorizonsDiplomacyForecast(const CGHeroInstance & hero) const
{
	newHorizonsDiplomacy::ForecastInput input;
	input.usesNewHorizonsRules = newHorizonsDiplomacy::usesNewHorizonsRules(hero.getPerkState().getRules());
	input.skillRank = hero.getPerkSkillRank(newHorizonsDiplomacy::SKILL_ID);
	input.negotiator = hero.hasActivePerk(newHorizonsDiplomacy::SKILL_ID,
		newHorizonsDiplomacy::NEGOTIATOR_ID);
	input.itemPoints = newHorizonsItemDay::mapEffect(hero, BonusType::NEUTRAL_JOINING_THRESHOLD);
	input.grandDiplomat = hero.hasActivePerk(newHorizonsDiplomacy::SKILL_ID,
		newHorizonsDiplomacy::GRAND_DIPLOMAT_ID);
	input.recruitmentPact = hero.hasNewHorizonsRecruitmentPact(cb->getCalendar().getCurrentDay());
	input.legendaryReputation = hero.canUseNewHorizonsLegendaryReputation(cb->getCalendar().getMonth());
	input.heroArmyValue = hero.getArmyStrengthPerceivedByOthers();
	input.joiningAmount = getStackCount(SlotID(0));
	input.encounterEligible = diplomacyEligible
		&& (tempOwner == PlayerColor::UNFLAGGABLE || tempOwner == PlayerColor::NEUTRAL)
		&& initialCharacter != Character::SAVAGE && input.joiningAmount > 0;
	input.authoredFree = initialCharacter == Character::COMPLIANT && !joinOnlyForMoney;

	const auto * creature = getCreature();
	if(creature)
	{
		input.creatureArmyValue = getArmyStrength();
		input.goldCostPerCreature = newHorizonsItemDay::joiningPrice(hero, creature->getRecruitCost(EGameResID::GOLD));
		input.commonCause = hero.hasActivePerk(newHorizonsDiplomacy::SKILL_ID,
			newHorizonsDiplomacy::COMMON_CAUSE_ID)
			&& creature->getFactionID() == hero.getFactionID();
	}
	else
	{
		input.encounterEligible = false;
	}

	return newHorizonsDiplomacy::resolveForecast(input);
}

void CGCreature::onSuccessfulNewHorizonsRecruitment(IGameEventCallback & gameEvents,
	const CGHeroInstance & hero) const
{
	const bool neutralStack = tempOwner == PlayerColor::NEUTRAL || tempOwner == PlayerColor::UNFLAGGABLE;
	if(!neutralStack || !diplomacyEligible || initialCharacter == Character::SAVAGE
		|| !newHorizonsDiplomacy::usesNewHorizonsRules(hero.getPerkState().getRules())
		|| !hero.hasActivePerk(newHorizonsDiplomacy::SKILL_ID, newHorizonsDiplomacy::RECRUITMENT_PACT_ID))
		return;

	const int32_t currentDay = cb->getCalendar().getCurrentDay();
	if(currentDay < 0)
		return;

	const int64_t expiryDay = static_cast<int64_t>(currentDay) + 7;
	const auto maximumDay = std::numeric_limits<int32_t>::max();
	const int32_t pactExpiryDay = static_cast<int32_t>(std::min<int64_t>(expiryDay, maximumDay));
	updateDiplomacyWeeklyState(gameEvents, hero, hero.getNewHorizonsPeacemakerLastWeek(),
		hero.getNewHorizonsPacifiedCreatureId(), hero.getNewHorizonsTributeLastWeek(), pactExpiryDay);
}

bool CGCreature::passableFor(const CGHeroInstance * hero) const
{
	if(!hero)
		return false;
	if(tempOwner != PlayerColor::NEUTRAL && tempOwner != PlayerColor::UNFLAGGABLE)
		return CGObjectInstance::passableFor(hero);

	const auto calendar = cb->getCalendar();
	const int week = newHorizonsMuster::absoluteWeek(calendar.getCurrentDay(), calendar.getDaysInWeek());
	if(hero->isNewHorizonsCreaturePacified(id, week))
		return true;

	return CGObjectInstance::passableFor(hero);
}

void CGCreature::pickRandomObject(IGameRandomizer & gameRandomizer)
{
	switch(ID.toEnum())
	{
		case MapObjectID::RANDOM_MONSTER:
			subID = gameRandomizer.rollCreature();
			break;
		case MapObjectID::RANDOM_MONSTER_L1:
			subID = gameRandomizer.rollCreature(1);
			break;
		case MapObjectID::RANDOM_MONSTER_L2:
			subID = gameRandomizer.rollCreature(2);
			break;
		case MapObjectID::RANDOM_MONSTER_L3:
			subID = gameRandomizer.rollCreature(3);
			break;
		case MapObjectID::RANDOM_MONSTER_L4:
			subID = gameRandomizer.rollCreature(4);
			break;
		case MapObjectID::RANDOM_MONSTER_L5:
			subID = gameRandomizer.rollCreature(5);
			break;
		case MapObjectID::RANDOM_MONSTER_L6:
			subID = gameRandomizer.rollCreature(6);
			break;
		case MapObjectID::RANDOM_MONSTER_L7:
			subID = gameRandomizer.rollCreature(7);
			break;
	}

	try {
		// sanity check
		LIBRARY->objtypeh->getHandlerFor(MapObjectID::MONSTER, subID);
	}
	catch (const std::out_of_range & )
	{
		// Try to generate some debug information if sanity check failed
		CreatureID creatureID(subID.getNum());
		throw std::out_of_range("Failed to find handler for creature " + std::to_string(creatureID.getNum()) + ", identifier:" + creatureID.toEntity(LIBRARY)->getJsonKey());
	}

	ID = MapObjectID::MONSTER;
	setType(ID, subID);
}

void CGCreature::initObj(IGameRandomizer & gameRandomizer)
{
	blockVisit = true;
	switch(initialCharacter)
	{
		case Character::COMPLIANT:
			agression = -4;
			break;
		case Character::FRIENDLY:
			agression = gameRandomizer.getDefault().nextInt(1, 7);
			break;
		case Character::AGGRESSIVE:
			agression = gameRandomizer.getDefault().nextInt(1, 10);
			break;
		case Character::HOSTILE:
			agression = gameRandomizer.getDefault().nextInt(4, 10);
			break;
		case Character::SAVAGE:
			agression = 10;
			break;
	}

	stacks[SlotID(0)]->setType(getCreature());
	const Creature * c = getCreature();
	if(stacks[SlotID(0)]->getCount() == 0)
	{
		stacks[SlotID(0)]->setCount(gameRandomizer.getDefault().nextInt(c->getAdvMapAmountMin(), c->getAdvMapAmountMax()));

		if(stacks[SlotID(0)]->getCount() == 0) //armies with 0 creatures are illegal
		{
			logGlobal->warn("Stack cannot have 0 creatures. Check properties of %s", c->getJsonKey());
			stacks[SlotID(0)]->setCount(1);
		}
	}

	temppower = stacks[SlotID(0)]->getCount() * static_cast<int64_t>(1000);
	refusedJoining = false;
}

void CGCreature::newTurn(IGameEventCallback & gameEvents, IGameRandomizer & gameRandomizer) const
{//Works only for stacks of single type of size up to 2 millions
	if (!notGrowingTeam)
	{
		auto calendar = cb->getCalendar();
		if (stacks.begin()->second->getCount() < cb->getSettings().getInteger(EGameSettings::CREATURES_WEEKLY_GROWTH_CAP) && calendar.getDayOfWeek() == 1 && calendar.getCurrentDay() > 1)
		{
			ui32 power = static_cast<ui32>(temppower * (100 + cb->getSettings().getInteger(EGameSettings::CREATURES_WEEKLY_GROWTH_PERCENT)) / 100);
			gameEvents.setObjPropertyValue(id, ObjProperty::MONSTER_COUNT, std::min<uint32_t>(power / 1000, cb->getSettings().getInteger(EGameSettings::CREATURES_WEEKLY_GROWTH_CAP))); //set new amount
			gameEvents.setObjPropertyValue(id, ObjProperty::MONSTER_POWER, power); //increase temppower
		}
	}
	if (cb->getSettings().getBoolean(EGameSettings::MODULE_STACK_EXPERIENCE))
		gameEvents.setObjPropertyValue(id, ObjProperty::MONSTER_EXP, cb->getSettings().getInteger(EGameSettings::CREATURES_DAILY_STACK_EXPERIENCE)); //for testing purpose
}
void CGCreature::setPropertyDer(ObjProperty what, ObjPropertyID identifier)
{
	switch (what)
	{
		case ObjProperty::MONSTER_COUNT:
			stacks[SlotID(0)]->setCount(identifier.getNum());
			break;
		case ObjProperty::MONSTER_POWER:
			temppower = identifier.getNum();
			break;
		case ObjProperty::MONSTER_EXP:
			giveAverageStackExperience(identifier.getNum());
			break;
		case ObjProperty::MONSTER_REFUSED_JOIN:
			refusedJoining = identifier.getNum();
			break;
		case ObjProperty::NEW_HORIZONS_ARMY_INSPECTED:
			inspectedBy.insert(identifier.as<PlayerColor>());
			break;
	}
}

int CGCreature::takenAction(const CGHeroInstance *h, bool allowJoin) const
{
	//calculate relative strength of hero and creatures armies
	double relStrength = static_cast<double>(h->getValueForDiplomacy()) / getArmyStrength();

	int powerFactor;
	if(relStrength >= 7)
		powerFactor = 11;

	else if(relStrength >= 1)
		powerFactor = static_cast<int>(2 * (relStrength - 1));

	else if(relStrength >= 0.5)
		powerFactor = -1;

	else if(relStrength >= 0.333)
		powerFactor = -2;
	else
		powerFactor = -3;

	int count = 0; //how many creatures of similar kind has hero
	int totalCount = 0;

	for(const auto & elem : h->Slots())
	{
		bool isOurUpgrade = vstd::contains(getCreature()->upgrades, elem.second->getCreatureID());
		bool isOurDowngrade = vstd::contains(elem.second->getCreature()->upgrades, getCreatureID());

		if(isOurUpgrade || isOurDowngrade)
			count += elem.second->getCount();
		totalCount += elem.second->getCount();
	}

	int sympathy = 0; // 0 if hero have no similar creatures
	if(count)
		sympathy++; // 1 - if hero have at least 1 similar creature
	if(count*2 > totalCount)
		sympathy++; // 2 - hero have similar creatures more that 50%

	//WANDERING_CREATURES_JOIN_BONUS is a disposition factor, not a mastery level - it is only capped here
	//because in H3, easiest difficulty grants a bonus equal to one more level of Diplomacy, up to expert
	static constexpr int maxDiplomacyDisposition = 3; // as granted by expert Diplomacy
	int diplomacy = std::min<int>(h->valOfBonuses(BonusType::WANDERING_CREATURES_JOIN_BONUS), maxDiplomacyDisposition);
	int charisma = powerFactor + diplomacy + sympathy;

	const auto forecast = getNewHorizonsDiplomacyForecast(*h);
	if(forecast.usesNewHorizonsRules)
	{
		if(allowJoin && forecast.willing)
		{
			if(forecast.goldCost() == 0)
				return JOIN_FOR_FREE;
			if(forecast.normalGoldCostFitsAction)
				return static_cast<int>(forecast.normalGoldCost);
		}
	}
	else if(charisma >= agression && allowJoin
		&& cb->getSettings().getInteger(EGameSettings::CREATURES_JOINING_PERCENTAGE) > 0)
	{
		if((cb->getSettings().getBoolean(EGameSettings::CREATURES_ALLOW_JOINING_FOR_FREE) || initialCharacter == Character::COMPLIANT) && diplomacy + sympathy + 1 >= agression && !joinOnlyForMoney)
			return JOIN_FOR_FREE;

		if(diplomacy * 2 + sympathy + 1 >= agression)
		{
			int32_t recruitCost = getCreature()->getRecruitCost(EGameResID::GOLD);
			int32_t stackCount = getStackCount(SlotID(0));
			return recruitCost * stackCount; //join for gold
		}
	}
	else if(charisma < agression)
	{
		return FIGHT;
	}

	//we are still here - creatures have not joined hero, flee or fight

	if (charisma > agression && !neverFlees)
		return FLEE;
	else
		return FIGHT;
}

void CGCreature::fleeDecision(IGameEventCallback & gameEvents, const CGHeroInstance *h, ui32 pursue) const
{
	if(refusedJoining)
		gameEvents.setObjPropertyValue(id, ObjProperty::MONSTER_REFUSED_JOIN, false);

	if(pursue)
	{
		fight(gameEvents, h);
	}
	else
	{
		gameEvents.removeObject(this, h->getOwner());
	}
}

void CGCreature::joinDecision(IGameEventCallback & gameEvents, const CGHeroInstance *h, int cost, ui32 accept) const
{
	const auto forecast = getNewHorizonsDiplomacyForecast(*h);
	const bool neutralContact = tempOwner == PlayerColor::NEUTRAL || tempOwner == PlayerColor::UNFLAGGABLE;
	const bool pactResponse = !refusedJoining && neutralContact && forecast.usesNewHorizonsRules
		&& h->hasNewHorizonsRecruitmentPact(cb->getCalendar().getCurrentDay());

	if(!accept)
	{
		const int refusalAction = takenAction(h, false);
		if(pactResponse)
			consumeRecruitmentPact(gameEvents, *h);

		if(refusalAction == FLEE)
		{
			gameEvents.setObjPropertyValue(id, ObjProperty::MONSTER_REFUSED_JOIN, true);
			flee(gameEvents, h);
		}
		else //they fight
		{
			h->showInfoDialog(gameEvents, 87, 0, EInfoWindowMode::MODAL);//Insulted by your refusal of their offer, the monsters attack!
			fight(gameEvents, h);
		}
	}
	else //accepted
	{
		if(h->getArmyCommand())
		{
			const auto count = forecast.usesNewHorizonsRules ? forecast.joiningAmount : getJoiningAmount();
			std::vector<newHorizonsHeroes::RecruitmentSlot> incoming;
			for(const auto & [slot, stack] : Slots()) incoming.push_back({slot, stack->getCreatureID(), count});
			if(!newHorizonsHeroes::planCommandArmyAddition(*h, newHorizonsHeroes::commandArmySlots(*h), incoming))
			{
				InfoWindow window;
				window.player = h->getOwner();
				window.text.appendRawString("These creatures cannot fit your unlocked army slots. No Gold or Recruitment Pact was spent.");
				gameEvents.showInfoDialog(&window);
				return;
			}
		}
		if(const auto refusal = cost > 0 ? newHorizonsHeroes::hardLeadership::paidJoinRefusal(*h, *this,
			forecast.usesNewHorizonsRules ? forecast.joiningAmount : getJoiningAmount()) : std::nullopt)
		{
			InfoWindow window;
			window.player = h->getOwner();
			window.text = *refusal;
			gameEvents.showInfoDialog(&window);
			return;
		}
		if(!gameEvents.validateNeutralDiplomacyOffer(this, h, cost))
		{
			showExpiredDiplomacyOffer(gameEvents, h);
			return;
		}
		int64_t requiredGold = cost;
		int64_t joiningAmount = getJoiningAmount();
		if(forecast.usesNewHorizonsRules)
		{
			const int64_t expectedGold = forecast.goldCost();
			if(refusedJoining || !forecast.willing
				|| (!forecast.authoredFree && !forecast.normalGoldCostFitsAction)
				|| cost != expectedGold)
			{
				if(pactResponse)
					consumeRecruitmentPact(gameEvents, *h);
				showExpiredDiplomacyOffer(gameEvents, h);
				return;
			}
			requiredGold = expectedGold;
			joiningAmount = forecast.joiningAmount;
		}

		if(cb->getResource(h->tempOwner, EGameResID::GOLD) < requiredGold) //player don't have enough gold!
		{
			if(pactResponse)
				consumeRecruitmentPact(gameEvents, *h);

			InfoWindow iw;
			iw.player = h->tempOwner;
			iw.text.appendTextID("core.genrltxt.29");  //You don't have enough gold
			gameEvents.showInfoDialog(&iw);

			//act as if player refused
			joinDecision(gameEvents, h, cost, false);
			return;
		}

		if(pactResponse)
			consumeRecruitmentPact(gameEvents, *h);

		//take gold
		if(requiredGold)
			gameEvents.giveResource(h->tempOwner, EGameResID::GOLD, -static_cast<int32_t>(requiredGold));

		giveReward(gameEvents, h);

		for(auto & stack : this->stacks)
			stack.second->setCount(joiningAmount);

		gameEvents.tryJoiningArmy(this, h, true, true);
	}
}

void CGCreature::fight(IGameEventCallback & gameEvents, const CGHeroInstance * h) const
{
	const auto formation = getBattleFormation(h);
	const SlotID sourceSlot = stacks.begin()->first;
	for(size_t slot = 1; slot < formation.stacks.size(); ++slot)
		gameEvents.moveStack(StackLocation(id, sourceSlot), StackLocation(id, SlotID(static_cast<si32>(slot))), formation.stacks[slot]);

	if(formation.upgradedStack)
	{
		const SlotID slotID(static_cast<si32>(*formation.upgradedStack));
		auto it = RandomGeneratorUtil::nextItem(getStack(slotID).getCreature()->upgrades, gameEvents.getRandomGenerator());
		gameEvents.changeStackType(StackLocation(id, slotID), it->toCreature());
	}

	gameEvents.startBattle(h, this);

}

void CGCreature::flee(IGameEventCallback & gameEvents, const CGHeroInstance * h) const
{
	BlockingDialog ynd(true,false);
	ynd.player = h->tempOwner;
	ynd.text.appendTextID("core.advevent.91");
	ynd.text.replaceName(getCreatureID(), getStackCount(SlotID(0)));
	gameEvents.showBlockingDialog(this, &ynd);
}

void CGCreature::battleFinished(IGameEventCallback & gameEvents, const CGHeroInstance *hero, const BattleResult &result) const
{
	if(result.winner == BattleSide::ATTACKER)
	{
		giveReward(gameEvents, hero);
		gameEvents.removeObject(this, hero->getOwner());
	}
	else if(result.winner == BattleSide::NONE) // draw
	{
		// guarded reward is lost forever on draw
		gameEvents.removeObject(this, result.attacker);
	}
	else
	{
		//merge stacks into one
		TSlots::const_iterator i;
		const CCreature * cre = getCreature();
		for(i = stacks.begin(); i != stacks.end(); i++)
		{
			if(cre->isMyDirectUpgrade(i->second->getCreature()))
			{
				gameEvents.changeStackType(StackLocation(id, i->first), cre); //un-upgrade creatures
			}
		}

		//first stack has to be at slot 0 -> if original one got killed, move there first remaining stack
		if(!hasStackAtSlot(SlotID(0)))
			gameEvents.moveStack(StackLocation(id, stacks.begin()->first), StackLocation(id, SlotID(0)), stacks.begin()->second->getCount());

		while(stacks.size() > 1) //hopefully that's enough
		{
			// TODO it's either overcomplicated (if we assume there'll be only one stack) or buggy (if we allow multiple stacks... but that'll also cause troubles elsewhere)
			i = stacks.end();
			i--;
			SlotID slot = getSlotFor(i->second->getCreature());
			if(slot == i->first) //no reason to move stack to its own slot
				break;
			else
				gameEvents.moveStack(StackLocation(id, i->first), StackLocation(id, slot), i->second->getCount());
		}

		gameEvents.setObjPropertyValue(id, ObjProperty::MONSTER_POWER, stacks.begin()->second->getCount() * 1000); //remember casualties
	}
}

void CGCreature::blockingDialogAnswered(IGameEventCallback & gameEvents, const CGHeroInstance *hero, int32_t answer) const
{
	const auto forecast = getNewHorizonsDiplomacyForecast(*hero);
	const bool neutralContact = tempOwner == PlayerColor::NEUTRAL || tempOwner == PlayerColor::UNFLAGGABLE;
	const bool pactResponse = !refusedJoining && neutralContact && forecast.usesNewHorizonsRules
		&& hero->hasNewHorizonsRecruitmentPact(cb->getCalendar().getCurrentDay());
	if(answer && !gameEvents.validateNeutralDiplomacyOffer(this, hero, forecast.goldCost()))
	{
		showExpiredDiplomacyOffer(gameEvents, hero);
		return;
	}
	auto action = takenAction(hero, !refusedJoining);
	if(forecast.usesNewHorizonsRules)
	{
		if(action == FLEE)
		{
			if(pactResponse)
				consumeRecruitmentPact(gameEvents, *hero);
			fleeDecision(gameEvents, hero, answer);
			return;
		}
		if(action == FIGHT)
		{
			if(pactResponse)
				consumeRecruitmentPact(gameEvents, *hero);
			showExpiredDiplomacyOffer(gameEvents, hero);
			return;
		}

		const int64_t expectedGold = forecast.goldCost();
		if(refusedJoining || !forecast.willing
			|| (!forecast.authoredFree && !forecast.normalGoldCostFitsAction)
			|| action != expectedGold)
		{
			if(pactResponse)
				consumeRecruitmentPact(gameEvents, *hero);
			showExpiredDiplomacyOffer(gameEvents, hero);
			return;
		}
		joinDecision(gameEvents, hero, static_cast<int>(expectedGold), answer);
		return;
	}

	if(!refusedJoining && action >= JOIN_FOR_FREE) //higher means price
		joinDecision(gameEvents, hero, action, answer);
	else if(action != FIGHT)
		fleeDecision(gameEvents, hero, answer);
	else
		assert(0);
}

CGCreature::BattleFormation CGCreature::getBattleFormation(const CGHeroInstance * hero) const
{
	//source: http://heroescommunity.com/viewthread.php3?TID=27539&PID=1266335#focus
	const int stackCount = getNumberOfStacks(hero);
	const int amount = getStackCount(SlotID(0));
	const int largerStacks = amount % stackCount;

	BattleFormation result;
	for(int slot = 0; slot < stackCount; ++slot)
		result.stacks.push_back(amount / stackCount + (slot < largerStacks ? 1 : 0));

	if(stackCount > 1 && containsUpgradedStack() && !getCreature()->upgrades.empty())
		result.upgradedStack = static_cast<size_t>(stackCount / 2);
	return result;
}

bool CGCreature::containsUpgradedStack() const
{
	//source http://heroescommunity.com/viewthread.php3?TID=27539&PID=830557#focus

	static constexpr float a = 2992.911117f;
	static constexpr float b = 14174.264968f;
	static constexpr float c = 5325.181015f;
	static constexpr float d = 32788.727920f;

	switch (upgradedStackPresence)
	{
		case UpgradedStackPresence::ALWAYS:
			return true;
		case UpgradedStackPresence::NEVER:
			return false;
		default:
		{
			int val = static_cast<int>(std::floor(a * visitablePos().x + b * visitablePos().y + c * visitablePos().z + d));
			return ((val % 32768) % 100) < 50;
		}
	}
}

int CGCreature::getNumberOfStacks(const CGHeroInstance * hero) const
{
	if(stacksCount > 0)
		return stacksCount;

	int split = 0;
	if (hero->hasBonusOfType(BonusType::FORCE_NEUTRAL_ENCOUNTER_STACK_COUNT))
		split = getNumberOfStacksFromBonus(hero);

	if(split == 0)
	 split = getDefaultNumberOfStacks(hero);

	vstd::amin(split, getStack(SlotID(0)).getCount()); //can't divide into more stacks than creatures total
	vstd::amin(split, 7);   
	vstd::amax(split, 1);
	return split;
}

int CGCreature::getNumberOfStacksFromBonus(const CGHeroInstance * hero) const
{
	auto bonus = hero->getBonus(Selector::type()(BonusType::FORCE_NEUTRAL_ENCOUNTER_STACK_COUNT));
	if(bonus->val > 0)
		return bonus->val;

	if (!bonus->parameters)
		return 0;

	auto addInfo = bonus->parameters->toVector();
	if(addInfo.empty())
		return 0;
	const size_t maxEntries = std::min<size_t>(addInfo.size(), 7);
	int total = 0;
	for(size_t i = 0; i < maxEntries; i++)
		total += std::max<int>(0, addInfo[i]);

	if(total <= 0)
		return 0;

	ui32 R2 = hashByPosition();
	int R4 = R2 % total + 1;

	int acc = 0;
	for(size_t i = 0; i < maxEntries; i++)
	{
		acc += std::max<int>(0, addInfo[i]);
		if(R4 <= acc)
			return static_cast<int>(i + 1);
	}
	return 0;
}

int CGCreature::getDefaultNumberOfStacks(const CGHeroInstance *hero) const
{
	//source http://heroescommunity.com/viewthread.php3?TID=27539&PID=1266094#focus

	double strengthRatio = static_cast<double>(hero->getArmyStrength()) / getArmyStrength();
	int split = 1;

	if (strengthRatio < 0.5f)
		split = 7;
	else if (strengthRatio < 0.67f)
		split = 6;
	else if (strengthRatio < 1)
		split = 5;
	else if (strengthRatio < 1.5f)
		split = 4;
	else if (strengthRatio < 2)
		split = 3;
	else
		split = 2;

	ui32 R2 = hashByPosition();

	int R4 = R2 % 100 + 1;

	if(stacksCount == -3)
		;
	else if (stacksCount == -2 || R4 <= 20)
		split -= 1;
	else if(stacksCount == 0 || R4 >= 80)
		split += 1;

	vstd::amin(split, getStack(SlotID(0)).getCount()); //can't divide into more stacks than creatures total
	vstd::amin(split, 7); //can't have more than 7 stacks

	return split;
}

ui32 CGCreature::hashByPosition() const
{
	ui32 a = 1550811371u;
	ui32 b = 3359066809u;
	ui32 c = 1943276003u;
	ui32 d = 3174620878u;

	ui32 R1 = a * static_cast<ui32>(visitablePos().x) + b * static_cast<ui32>(visitablePos().y) + c * static_cast<ui32>(visitablePos().z) + d;
	ui32 R2 = (R1 >> 16) & 0x7fff;

	return R2;
}

static const std::vector<std::string> CHARACTER_JSON  =
{
	"compliant", "friendly", "aggressive", "hostile", "savage", "custom"
};

void CGCreature::serializeJsonOptions(JsonSerializeFormat & handler)
{
	handler.serializeEnum("character", initialCharacter, CHARACTER_JSON);
	handler.serializeBool("diplomacyEligible", diplomacyEligible, true);

	if(handler.saving)
	{
		if(hasStackAtSlot(SlotID(0)))
		{
			si32 amount = getStack(SlotID(0)).getCount();
			handler.serializeInt("amount", amount, 0);
		}
	}
	else
	{
		si32 amount = 0;
		handler.serializeInt("amount", amount);
		auto hlp = std::make_unique<CStackInstance>(cb);
		hlp->setCount(amount);
		//type will be set during initialization
		putStack(SlotID(0), std::move(hlp));
	}

	resources.serializeJson(handler, "rewardResources");

	handler.serializeId("rewardArtifact", gainedArtifact, ArtifactID(ArtifactID::NONE));

	handler.serializeBool("noGrowing", notGrowingTeam);
	handler.serializeBool("neverFlees", neverFlees);
	handler.serializeStruct("rewardMessage", message);
}
