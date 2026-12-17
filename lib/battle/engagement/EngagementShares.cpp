/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementShares.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsArchery.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsConfluxCombatSpecialties.h"
#include "../NewHorizonsFocusMagic.h"
#include "../resistance/ResistanceAttackPreparation.h"
#include "../../CStack.h"
#include "../../spells/CSpell.h"
#include "../../spells/ISpellMechanics.h"
#include "../../spells/IncomingMagicalDamage.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
AreaVictims areaVictims(const CBattleInfoCallback & battle, const CStack & actor, const Unit * victim, BattleHex aim,
	bool ranged, BattleHex actorPos, const std::function<std::pair<Units, bool>()> & attacked)
{
	AreaVictims result;
	const auto addOnce = [&result, victim](const Unit * unit)
	{
		if(unit != victim && unit->alive() && !vstd::contains(result.units, unit))
			result.units.push_back(unit);
	};
	// A shot Focus Magic turned into a spell strikes only its target.
	if(ranged && newHorizonsFocusMagic::converted(actor))
		return result;
	const auto & [struck, customAnimation] = attacked ? attacked() : battle.getAttackedCreatures(&actor, aim, ranged, actorPos);
	for(const auto * unit : struck)
		addOnce(unit);
	result.customAnimation = customAnimation;
	const auto bonus = actor.getBonus(Selector::type()(BonusType::SPELL_LIKE_ATTACK));
	if(!bonus || !ranged || !bonus->subtype.hasValue())
		return result;
	result.spellLike = bonus->subtype.as<SpellID>();
	const auto * spell = result.spellLike.toSpell();
	spells::BattleCast event(&battle, &actor, spells::Mode::SPELL_LIKE_ATTACK, spell);
	event.setSpellLevel(bonus->val);
	Target target;
	target.emplace_back(victim, aim);
	for(const CStack * stack : spell->battleMechanics(&event)->getAffectedStacks(target))
		addOnce(stack);
	return result;
}

namespace shares
{
namespace
{
/// beginRainOfArrows: an ordinary shooter's volley at an enemy, once an activation, for a hero with the perk.
bool sharesRain(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & shooter, const Unit & target)
{
	const bool volley = std::ranges::any_of(engagement.blows, [&engagement](const Blow & blow)
	{
		return blow.actor == engagement.attacker && blow.ranged;
	});
	return volley && !battle.battleMatchOwner(&shooter, &target, true)
		&& newHorizonsArchery::isOrdinaryPhysicalShooter(&shooter)
		&& newHorizonsArchery::hasRainOfArrows(battle.battleGetOwnerHero(&shooter))
		&& shooter.acquireState()->archeryRainOfArrowsActivationSerial != battle.getBattle()->getActivationSerial();
}

int sharesLowestHex(const Unit & unit)
{
	int result = GameConstants::BFIELD_SIZE;
	for(const auto & hex : unit.getHexes())
		if(hex.isValid())
			result = std::min(result, static_cast<int>(hex.toInt()));
	return result;
}
}

std::vector<Share> describe(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender)
{
	std::vector<Share> result;
	const auto * attackerStack = battle.battleGetStackByID(attacker.unitId(), false);
	const auto * defenderStack = battle.battleGetStackByID(defender.unitId(), false);
	if(!attackerStack || !defenderStack)
		return result;
	// makeAttack aims the attacker's blows at the action's hex and an answer at the attacker.
	const auto from = engagement.leg.from.isValid() ? engagement.leg.from : attacker.getPosition();
	const auto aim = engagement.leg.aim.isValid() ? engagement.leg.aim : defender.getPosition();
	const bool cleaves = battle.battleCanTriggerCleave(&attacker);
	// Each side strikes every blow of a kind from one hex at one aim: its area is read once.
	std::array<std::optional<AreaVictims>, 4> areas;
	for(int index = 0; index < static_cast<int>(engagement.blows.size()); ++index)
	{
		const auto & blow = engagement.blows[index];
		const bool attackers = blow.actor == engagement.attacker;
		const auto & actor = attackers ? *attackerStack : *defenderStack;
		auto & area = areas[(attackers ? 2 : 0) + (blow.ranged ? 1 : 0)];
		if(!area)
			area = areaVictims(battle, actor, attackers ? &defender : &attacker, attackers ? aim : from, blow.ranged,
				attackers ? from : BattleHex::INVALID);
		if(const int jumps = blow.ranged && !actor.hasBonusOfType(BonusType::SPELL_LIKE_ATTACK)
			? newHorizonsConfluxCombat::stormHeraldJumps(battle, actor) : 0; jumps > 0)
			result.push_back({.kind = ShareKind::JUMP, .ofBlow = index, .jumps = jumps});
		const auto * spell = area->spellLike.hasValue() ? area->spellLike.toSpell() : nullptr;
		for(const auto * unit : area->units)
			if(unit->unitId() != attacker.unitId() && unit->unitId() != defender.unitId())
				result.push_back({.victim = unit->unitId(), .ofBlow = index,
					.immune = spell && spells::immuneToDamageOf(*spell, *unit)});
		if(cleaves && attackers && !blow.ranged && blow.role == BlowRole::PRIMARY)
			result.push_back({.kind = ShareKind::CLEAVE, .ofBlow = index});
	}
	if(!engagement.blows.empty() && sharesRain(battle, engagement, attacker, defender))
		result.push_back({.kind = ShareKind::RAIN, .ofBlow = static_cast<int>(engagement.blows.size()) - 1,
			.percentOfDealt = newHorizonsArchery::RAIN_OF_ARROWS_DAMAGE_PERCENT});
	return result;
}

const Unit * rainVictim(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target,
	const std::function<const Unit &(const Unit &)> & current)
{
	const auto besideTarget = [&target](const Unit & candidate)
	{
		for(const auto & hex : candidate.getHexes())
			for(const auto & targetHex : target.getHexes())
				if(hex.isValid() && targetHex.isValid() && BattleHex::getDistance(hex, targetHex) == 1)
					return true;
		return false;
	};
	const Unit * result = nullptr;
	for(const auto * live : battle.battleGetUnitsIf([](const Unit * unit) { return unit->alive(); }))
	{
		const auto & candidate = current(*live);
		if(candidate.unitId() == target.unitId() || !candidate.alive() || battle.battleMatchOwner(&shooter, &candidate, true)
			|| !besideTarget(candidate))
			continue;
		if(!result || candidate.getAvailableHealth() > result->getAvailableHealth()
			|| (candidate.getAvailableHealth() == result->getAvailableHealth()
				&& std::pair{sharesLowestHex(candidate), candidate.unitId()} < std::pair{sharesLowestHex(*result), result->unitId()}))
			result = &candidate;
	}
	return result;
}

std::pair<int64_t, bool> rainDamage(const Unit & shooter, const Unit & victim, const Share & share, int64_t dealt)
{
	const auto part = dealt * share.percentOfDealt / 100;
	const bool magical = newHorizonsCombatSkills::bearsMagicShot(&shooter);
	return {magical ? resistance::magicShotShareDamage(victim, part) : part, magical};
}
}
}

VCMI_LIB_NAMESPACE_END
