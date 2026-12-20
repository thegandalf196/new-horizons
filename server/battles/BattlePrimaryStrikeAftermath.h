/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsSerpentsEmbrace.h"
#include "BattleToxicSting.h"
#include "BattleCartEffects.h"
#include "../../lib/battle/NewHorizonsAttackControllers.h"
#include "../../lib/battle/NewHorizonsOrdinaryStrike.h"
struct BattleAttackInfo;
namespace battlePrimaryStrikeAftermath
{
struct Prepared
{
	uint32_t source = 0;
	uint32_t target = 0;
	bool gaze = false;
	bool specialtySpellStrike = false;
	int stunChance = 0;
	newHorizonsAttackControllers::Strike attackController;
	std::optional<newHorizonsToxicSting::Plan> toxicSting;
	newHorizonsCartEffects::PrimaryHit equipment;
	bool hostilePrimaryMelee = false;
	std::optional<newHorizonsSerpentsEmbrace::PreparedBinding> binding;
	/// strikeAftermath::primaryPlans, sent in order.
	std::vector<newHorizonsOrdinaryStrike::EffectPlan> plans;
};
Prepared prepare(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	const std::vector<BattleStackAttacked> & hits);
void recordPrimaryMelee(const Prepared & prepared, std::optional<uint32_t> * victim);
void apply(CGameHandler & game, const CBattleInfoCallback & battle, const Prepared & prepared);
void applyOrdinaryEffect(CGameHandler & game, const CBattleInfoCallback & battle,
	const newHorizonsOrdinaryStrike::EffectPlan & effectPlan);
}
