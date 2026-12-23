/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorFactionService.h"
#include "GovernorExpansionService.h"
#include "CGameHandler.h"
#include "../lib/CPlayerState.h"
#include "../lib/bonuses/Bonus.h"
#include "../lib/entities/hero/CHeroHandler.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/GameLibrary.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/GovernorFactionPrograms.h"
#include "../lib/mapObjects/GovernorProjectExpansion.h"
#include "../lib/mapping/CMap.h"
#include "../lib/networkPacks/PacksForClient.h"

#include <limits>

namespace newHorizonsGovernors
{
namespace
{
TExpType seminarExperience(const CGHeroInstance & hero, int percent)
{
	const TExpType next = LIBRARY->heroh->reqExp(hero.level + 1);
	const TExpType missing = next > hero.exp ? next - hero.exp : 0;
	return hero.calculateXp((missing / 100) * percent + (missing % 100) * percent / 100);
}

void postHorses(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero, int percent)
{
	const int32_t oldLimit = hero.movementPointsLimit();
	const int32_t oldRemaining = hero.movementPointsRemaining();
	Bonus bonus(BonusDuration::ONE_DAY, BonusType::MOVEMENT, BonusSource::OBJECT_INSTANCE, percent, BonusSourceID(town.id));
	bonus.subtype = BonusCustomSubtype::heroMovementLand;
	bonus.valType = BonusValueType::PERCENT_TO_BASE;
	bonus.stacking = stablesMovementStacking();
	bonus.description = MetaString::createFromRawString("Post Horses");
	GiveBonus grant(GiveBonus::ETarget::OBJECT, hero.id, bonus);
	handler.giveHeroBonus(&grant);
	// The day's Movement was already refilled; raise it by the limit's increase, keeping any carried Movement.
	const int64_t carried = std::max<int64_t>(0, static_cast<int64_t>(oldRemaining) - oldLimit);
	const int64_t limit = static_cast<int64_t>(hero.movementPointsLimit()) + carried;
	const auto clamped = static_cast<int32_t>(std::min<int64_t>(limit, std::numeric_limits<int32_t>::max()));
	if(hero.movementPointsLimit() > oldLimit && hero.movementPointsRemaining() != clamped)
	{
		SetMovePoints refill(hero.id, clamped);
		refill.dailyLimitRefill = true;
		handler.sendAndApply(refill);
	}
}
}

void holdWarSeminar(CGameHandler & handler, const CGTownInstance & town, const CGHeroInstance & hero, bool atDawn)
{
	const int percent = warSeminarPercent(town);
	if(percent <= 0 || hero.getOwner() != town.getOwner() || weeklyAllowanceRemaining(town, ProjectType::WAR_SEMINARS) <= 0)
		return;
	const auto experience = seminarExperience(hero, percent);
	if(experience <= 0)
		return;
	// The receipt precedes the Experience, so a reentrant visit cannot hold a second seminar.
	spendWeeklyAllowance(handler, town, ProjectType::WAR_SEMINARS, 1);
	InfoWindow info;
	info.player = hero.getOwner();
	info.type = EInfoWindowMode::AUTO;
	info.text.appendRawString("War Seminars: %s studies at the Battle Scholar Academy and gains %d Experience.");
	info.text.replaceTextID(hero.getNameTextID());
	info.text.replaceNumber(experience);
	handler.sendAndApply(info);
	if(atDawn)
		handler.giveExperienceWithoutLevelUp(&hero, experience);
	else
		handler.giveExperience(&hero, experience);
}

void grantPostHorsesAtDawn(CGameHandler & handler, const CGTownInstance & town)
{
	const int percent = postHorsesPercent(town);
	const auto * player = handler.gameState().getPlayerState(town.getOwner(), false);
	if(percent <= 0 || !player)
		return;
	const auto & map = handler.gameState().getMap();
	for(const auto * hero : player->getHeroes())
		if(hero && !hero->inBoat() && hero->usesNewHorizonsMovement() && hero->getVisitedTown() == nullptr
			&& map.governorJurisdictionTown(hero->visitablePos()) == town.id)
			postHorses(handler, town, *hero, percent);
}
}
