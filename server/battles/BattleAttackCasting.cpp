/* Part of VCMI / New Horizons. GPL v2.0 or later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "BattleProcessor.h"
#include "BattleLivingStone.h"
#include "../../lib/battle/NewHorizonsPetrifyingBlood.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/AttackAbilityQueries.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/mapObjects/army/CArmedInstance.h"
#include "../../lib/spells/AbilityCaster.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/NewHorizonsSpecialtyProcs.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/gameState/CGameState.h"
namespace
{
bool rollSpellAfterAttack(CGameHandler & gameHandler, BattleProcessor & owner, const CBattleInfoCallback & battle,
	ObjectInstanceID ownerArmy, const battle::Unit & attacker, const CStack & defender, const CSpell & spell,
	bool castMe, int chance, bool obeliskGaze, int obeliskChanceBP)
{
	if(!castMe)
		return false;
	const auto attackerSide = battle.playerToSide(battle.battleGetOwner(&attacker));
	const auto defenderSide = battle.playerToSide(battle.battleGetOwner(&defender));
	const bool hostileTarget = (attackerSide == BattleSide::ATTACKER || attackerSide == BattleSide::DEFENDER)
		&& (defenderSide == BattleSide::ATTACKER || defenderSide == BattleSide::DEFENDER)
		&& defenderSide != attackerSide;
	if(obeliskGaze)
	{
		const auto drawGaze = [&gameHandler, ownerArmy, &attacker, obeliskChanceBP]()
		{
			if(obeliskChanceBP >= 10000) return true;
			if(obeliskChanceBP % 100 == 0)
				return gameHandler.randomizer->rollCombatAbility(ownerArmy,
					gameHandler.randomizer->prepareFavorableCreatureAbilityChance(attacker, obeliskChanceBP / 100));
			return gameHandler.getRandomGenerator().nextInt(0, 9999) < attacker.raisedAbilityChance(obeliskChanceBP);
		};
		return spell.isNegative() && hostileTarget
			? owner.resolveAdverseCombatRoll(battle.getBattle()->getBattleID(), defenderSide,
				obeliskChanceBP > 0 && attacker.raisedAbilityChance(obeliskChanceBP) < 10000, true, drawGaze)
			: drawGaze();
	}
	if(spell.isNegative() && hostileTarget)
	{
		const int effectiveChance = gameHandler.randomizer->prepareFavorableCreatureAbilityChance(attacker, chance);
		const auto drawHostileSpell = [&gameHandler, ownerArmy, effectiveChance]()
		{
			return gameHandler.randomizer->rollCombatAbility(ownerArmy, effectiveChance);
		};
		return owner.resolveAdverseCombatRoll(battle.getBattle()->getBattleID(), defenderSide,
			effectiveChance > 0 && effectiveChance < 100, true, drawHostileSpell);
	}
	return gameHandler.randomizer->rollFavorableCreatureAbility(ownerArmy, attacker, chance);
}
}

void BattleActionProcessor::attackCasting(const CBattleInfoCallback & battle, bool ranged, BonusType attackMode, const battle::Unit * attacker, const CStack * defender, SpellID onlySpell, bool specialtyStrike)
{
	const auto nativeBattleId = battle.getBattle()->getBattleID();
	const auto * nativeOwner = gameHandler->gameState().getBattle(nativeBattleId);
	const auto sourceId = attacker->unitId();
	const auto targetId = defender->unitId();
	ObjectInstanceID ownerArmy = battle.getBattle()->getSideArmy(attacker->unitSide())->id;

	auto additional = attackMode == BonusType::SPELL_AFTER_ATTACK
		? newHorizonsSpecialtyProcs::additionalAttackSpells(battle, *attacker, ranged) : std::vector<SpellID>{};
	if(!specialtyStrike) std::erase_if(additional, [](SpellID spell) { return spell != SpellID::POISON; });
	if(!attacker->hasBonusOfType(attackMode) && additional.empty())
		return;
	TConstBonusListPtr spells = attacker->getBonuses(Selector::type()(attackMode));
	std::set<SpellID> spellsToCast = getSpellsForAttackCasting(spells, defender);
	spellsToCast.insert(additional.begin(), additional.end());

	for(SpellID spellID : spellsToCast)
	{
		if(onlySpell.hasValue() && spellID != onlySpell)
			continue;
		if(!defender->alive())
		{
			logGlobal->debug("attackCasting: all attacked creatures have been killed");
			return;
		}
		const auto ability = attackAbilityQueries::parameters(*attacker, attackMode, spellID, ranged);
		const auto specialtyChance = specialtyStrike || (attackMode == BonusType::SPELL_AFTER_ATTACK && spellID == SpellID::POISON)
			? newHorizonsSpecialtyProcs::attackSpellChance(battle, *attacker, spellID, ranged) : std::nullopt;
		const bool obeliskGaze = ranged && attackMode == BonusType::SPELL_AFTER_ATTACK
			&& spellID == SpellID::STONE_GAZE && newHorizonsCartEffects::obeliskRangedGaze(battle, attacker);
		const int obeliskChanceBP = obeliskGaze
			? newHorizonsCartEffects::obeliskGazeChanceBasisPoints(
				newHorizonsCartEffects::cartScaling(newHorizonsCartEffects::commander(battle, attacker)))
			: 0;
		const bool castMe = ability.castMe || specialtyChance.has_value() || obeliskGaze;
		const CSpell * spell = SpellID(spellID).toSpell();
		spells::AbilityCaster caster(attacker, ability.spellLevel);
		spells::Target target;
		target.emplace_back(defender);
		spells::BattleCast parameters(&battle, &caster, spells::Mode::PASSIVE, spell);
		parameters.setCreatureAbilityDescriptor(creatureAbility::onHitSpell(*spell, battle.battleGetOwner(attacker)));
		auto m = spell->battleMechanics(&parameters);
		if(!m->canBeCastAt(target))
			continue;
		if(!rollSpellAfterAttack(*gameHandler, *owner, battle, ownerArmy, *attacker, *defender, *spell,
			castMe, specialtyChance.value_or(ability.chance), obeliskGaze, obeliskChanceBP))
			continue;
		const bool wasPetrified = spellID == SpellID::STONE_GAZE && newHorizonsPetrifyingBlood::isPetrified(*defender);
		parameters.cast(gameHandler->spellcastEnvironment(), target);
		const auto * current = gameHandler->gameState().getBattle(nativeBattleId);
		if(!current || current != nativeOwner) return;
		attacker = current->battleGetStackByID(sourceId, false);
		defender = current->battleGetStackByID(targetId, false);
		if(!attacker || !defender) return;
		if(spellID == SpellID::STONE_GAZE && !wasPetrified && newHorizonsPetrifyingBlood::isPetrified(*defender))
			battleLivingStone::afterPetrify(*gameHandler, battle, *attacker, *defender);
	}
}

std::set<SpellID> BattleActionProcessor::getSpellsForAttackCasting(const TConstBonusListPtr & spells, const CStack * defender)
{
	return attackAbilityQueries::spellsForAttackCasting(spells, *defender);
}

/// Legacy spell-casting abilities only - combat event reactions run from makeAttack instead, and
/// deliberately without these gates.
void BattleActionProcessor::handleAfterAttackCasting(const CBattleInfoCallback & battle, const CStack * attacker, const CStack * defender, const CombatEventPayload & payload, bool specialtyStrike)
{
	if(!attacker->alive()) // can be already dead, e.g. from retaliation
		return;

	if(defender->alive())
		attackCasting(battle, payload.ranged, BonusType::SPELL_AFTER_ATTACK, attacker, defender, SpellID(), specialtyStrike);
}
