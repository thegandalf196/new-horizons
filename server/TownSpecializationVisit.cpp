/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownSpecializationVisit.h"
#include "CGameHandler.h"
#include "../lib/bonuses/Bonus.h"
#include "../lib/bonuses/BonusList.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/GovernorFactionPrograms.h"
#include "../lib/mapObjects/GovernorFoundry.h"
#include "../lib/mapObjects/TownSpecialization.h"
#include "../lib/networkPacks/ObjProperty.h"
#include "../lib/networkPacks/PacksForClient.h"

namespace newHorizonsTowns
{
void applyCoachingInnVisit(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero)
{
	const auto specialty = specialization(town);
	if(!specialty || specialty->visitMovementPercent <= 0)
		return;

	const auto & stacking = newHorizonsGovernors::stablesMovementStacking();
	const auto existing = hero.getBonuses([&](const Bonus * bonus)
	{
		return bonus->type == BonusType::MOVEMENT
			&& bonus->subtype == BonusSubtypeID(BonusCustomSubtype::heroMovementLand)
			&& bonus->valType == BonusValueType::PERCENT_TO_BASE
			&& bonus->duration == BonusDuration::ONE_WEEK
			&& bonus->stacking == stacking
			&& bonus->val >= specialty->visitMovementPercent;
	});
	if(!existing->empty())
		return;

	const int32_t limitBefore = hero.movementPointsLimit();
	Bonus bonus(BonusDuration::ONE_WEEK, BonusType::MOVEMENT, BonusSource::OBJECT_INSTANCE,
		specialty->visitMovementPercent, BonusSourceID(town.id));
	bonus.subtype = BonusCustomSubtype::heroMovementLand;
	bonus.valType = BonusValueType::PERCENT_TO_BASE;
	bonus.stacking = stacking;
	bonus.description = MetaString::createFromRawString(specialty->name);

	GiveBonus grant(GiveBonus::ETarget::OBJECT, hero.id, bonus);
	handler.giveHeroBonus(&grant);

	if(!hero.inBoat())
		if(const int32_t raised = hero.movementPointsLimit() - limitBefore; raised > 0)
			handler.setMovePoints(hero.id, hero.movementPointsRemaining() + raised);
}

void applyVeteransHallArrival(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero)
{
	const auto specialty = specialization(town);
	if(!specialty || specialty->weeklyVisitExperience <= 0)
		return;
	if(!town.getOwner().isValidPlayer() || hero.getOwner() != town.getOwner())
		return;

	const int32_t currentWeek = newHorizonsGovernors::foundryWeek(handler.gameInfo().getCalendar());
	if(town.getSpecializationVisitLastWeek() == currentWeek)
		return;

	const auto experience = hero.calculateXp(specialty->weeklyVisitExperience);
	if(experience <= 0)
		return;

	// Mark the week before awarding Experience so a level-up callback cannot double-claim.
	handler.setObjPropertyValue(town.id, ObjProperty::NEW_HORIZONS_TOWN_SPEC_VISIT_WEEK, currentWeek);

	const auto before = hero.exp;
	handler.giveExperienceWithoutLevelUp(&hero, experience);
	InfoWindow info;
	info.player = hero.getOwner();
	info.type = EInfoWindowMode::AUTO;
	info.text.appendRawString(specialty->name + ": %s trains with the town's veterans and gains %d Experience.");
	info.text.replaceTextID(hero.getNameTextID());
	info.text.replaceNumber(hero.exp - before);
	handler.sendAndApply(info);

	handler.expGiven(&hero);
}
}
