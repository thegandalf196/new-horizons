/*
 * WeeklyFlaggedStructure.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CRewardableObject.h"

#include "CGHeroInstance.h"
#include "NewHorizonsEstatesPolicy.h"
#include "../callback/IGameEventCallback.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/hero/NewHorizonsDungeonAdventureSpecialties.h"
#include "../mapObjectConstructors/CRewardableConstructor.h"
#include "../networkPacks/PacksForClient.h"

/// The part of CRewardableObject for Windmills, Water Wheels and Mystical Gardens: a visitor raises a flag, and
/// the reward that is rolled every week goes to the owner without a visit. The first visit of a week without a
/// payment is an ordinary visit.

void CRewardableObject::setTakesFlag()
{
	takesFlag = true;
	if(getOwner() == PlayerColor::UNFLAGGABLE)
		setOwner(PlayerColor::NEUTRAL);
}

void CRewardableObject::readFlagRuleFromContent()
{
	if(ID == Obj::NO_OBJ)
		return;
	const auto constructor = std::dynamic_pointer_cast<const CRewardableConstructor>(getObjectHandler());
	if(constructor && constructor->getFlagSightRadius())
		setTakesFlag();
}

const IOwnableObject * CRewardableObject::asOwnable() const
{
	return takesFlag ? this : nullptr;
}

ResourceSet CRewardableObject::dailyIncome() const
{
	return {}; // Weekly and random, so no part of the daily sum, which also applies handicaps.
}

std::vector<CreatureID> CRewardableObject::providedCreatures() const
{
	return {};
}

int CRewardableObject::getSightRadius() const
{
	if(takesFlag)
		if(const auto constructor = std::dynamic_pointer_cast<const CRewardableConstructor>(getObjectHandler()))
			return constructor->getFlagSightRadius().value_or(CArmedInstance::getSightRadius());
	return CArmedInstance::getSightRadius();
}

ResourceSet CRewardableObject::getPaidThisWeek() const
{
	if(weeklyPayment.reward < 0 || weeklyPayment.reward >= static_cast<int32_t>(configuration.info.size()))
		return {};
	return configuration.info[weeklyPayment.reward].reward.resources;
}

void CRewardableObject::recordWeeklyPayment(IGameEventCallback & gameEvents, const WeeklyPayment & payment) const
{
	if(payment != weeklyPayment)
		gameEvents.setObjPropertyValue(id, ObjProperty::NEW_HORIZONS_WEEKLY_PAYMENT, payment.toNumber());
}

WeeklyVisitBonus CRewardableObject::weeklyVisitBonus(const CGHeroInstance * hero, const WeeklyPayment & payment) const
{
	WeeklyVisitBonus result;
	if(payment.reward < 0 || payment.reward >= static_cast<int32_t>(configuration.info.size()))
		return result;
	const auto & paid = configuration.info[payment.reward].reward.resources;
	if(!(payment.takenBonuses & WeeklyPayment::TAX_COLLECTOR))
		result.taxCollector = newHorizonsEstates::visitReward(paid, hero) - paid;
	if(!(payment.takenBonuses & WeeklyPayment::GOLD_SNIFFER))
		result.goldSniffer = newHorizonsHeroes::goldSnifferBonus(paid, hero, Obj(ID));
	if(result.taxCollector.nonZero())
		result.kinds |= WeeklyPayment::TAX_COLLECTOR;
	if(result.goldSniffer.nonZero())
		result.kinds |= WeeklyPayment::GOLD_SNIFFER;
	return result;
}

void CRewardableObject::visitWeeklyStructure(IGameEventCallback & gameEvents, const CGHeroInstance * hero) const
{
	const auto relations = cb->getPlayerRelations(hero->getOwner(), getOwner());
	if(relations == PlayerRelations::ALLIES)
		return;

	const bool raisesFlag = relations == PlayerRelations::ENEMIES;
	if(raisesFlag)
		gameEvents.setOwner(this, hero->getOwner());

	if(!wasVisitedBefore(hero))
	{
		doHeroVisit(gameEvents, hero);
		return;
	}

	const auto bonus = weeklyVisitBonus(hero, weeklyPayment);
	InfoWindow window;
	window.player = hero->getOwner();
	window.type = configuration.infoWindowType;
	window.text = getObjectName();
	window.text.appendEOL();
	window.text.appendTextID(raisesFlag ? "new-horizons.economy.weekly.flagRaisedLate" : "new-horizons.economy.weekly.nextDelivery");
	if(bonus.kinds)
	{
		const auto paid = getPaidThisWeek();
		const auto extra = bonus.taxCollector + bonus.goldSniffer;
		auto payment = weeklyPayment;
		payment.takenBonuses |= bonus.kinds;
		recordWeeklyPayment(gameEvents, payment);
		gameEvents.giveResources(hero->getOwner(), extra);

		newHorizonsEstates::appendVisitRewardBonus(window.text, paid, paid + bonus.taxCollector);
		newHorizonsHeroes::appendGoldSnifferBonus(window.text, bonus.goldSniffer);
		for(size_t resource = 0; resource < extra.size(); ++resource)
			if(extra[resource] > 0)
				window.components.emplace_back(ComponentType::RESOURCE, GameResID(resource), extra[resource]);
	}
	gameEvents.showInfoDialog(&window);
}

void CRewardableObject::configureInfoWindow(InfoWindow & infoWindow, const CGHeroInstance *, int) const
{
	if(!takesFlag)
		return;
	infoWindow.text.appendEOL();
	infoWindow.text.appendTextID("new-horizons.economy.weekly.flagRaised");
}

void CRewardableObject::payWeeklyOwner(IGameEventCallback & gameEvents) const
{
	WeeklyPayment payment;
	if(getOwner().isValidPlayer())
	{
		// There is no hero to ask, so only the calendar decides between the rewards.
		const auto calendar = cb->getCalendar();
		const auto due = std::ranges::find_if(configuration.info, [&calendar](const Rewardable::VisitInfo & info)
		{
			return info.visitType == Rewardable::EEventType::EVENT_FIRST_VISIT
				&& calendar.getCurrentDay() >= info.limiter.daysPassed
				&& (info.limiter.dayOfWeek == 0 || calendar.getDayOfWeek() == info.limiter.dayOfWeek);
		});
		if(due != configuration.info.end())
		{
			payment.reward = static_cast<int32_t>(std::distance(configuration.info.begin(), due));
			gameEvents.giveResources(getOwner(), due->reward.resources);
			gameEvents.setObjPropertyValue(id, ObjProperty::REWARD_CLEARED, true);
		}
	}
	recordWeeklyPayment(gameEvents, payment);
}

MetaString CRewardableObject::getWeeklyStructureText(PlayerColor player, bool includeDescription) const
{
	MetaString result = getObjectName();
	result.appendEOL();
	const bool owned = getOwner().isValidPlayer();
	if(owned)
		result.appendLocalString(EMetaText::ARRAY_TXT, 23 + getOwner().getNum());
	else
		result.appendTextID("new-horizons.economy.weekly.unowned");

	if(includeDescription)
	{
		result.appendEOL();
		result.appendTextID("new-horizons.economy.weekly.rule");
	}

	// Everybody may know that the week is paid, but only the owner's team what it was.
	const auto paid = getPaidThisWeek();
	if(includeDescription)
	{
		result.appendEOL();
		result.appendTextID(onceVisitableObjectCleared
			? "new-horizons.economy.weekly.alreadyPaid" : "new-horizons.economy.weekly.notYetPaid");
	}
	if(owned && paid.nonZero() && cb->getPlayerRelations(player, getOwner()) != PlayerRelations::ENEMIES)
	{
		result.appendEOL();
		result.appendTextID("new-horizons.economy.weekly.paid");
		for(size_t resource = 0; resource < paid.size(); ++resource)
			if(paid[resource] > 0)
			{
				result.appendRawString(" %d %s");
				result.replaceNumber(paid[resource]);
				result.replaceName(GameResID(resource));
			}
	}
	return result;
}
