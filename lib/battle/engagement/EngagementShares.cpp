/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementShares.h"
#include "EngagementWalkParts.h"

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
	// makeAttack aims the attacker's blows at the action's hex, from where the attacker moved to,
	// and an answer at the attacker standing there. The battle has not made the move yet, so the
	// unit aimed at and the attacker's body are named rather than read from the hexes.
	const auto from = engagement.leg.from.isValid() ? engagement.leg.from : attacker.getPosition();
	const auto aim = engagement.leg.aim.isValid() ? engagement.leg.aim : defender.getPosition();
	const bool cleaves = battle.battleCanTriggerCleave(&attacker);
	// A blow's area excludes its own victim, which Protect may change: read once per actor and victim.
	std::vector<std::tuple<uint32_t, uint32_t, bool, AreaVictims>> areas;
	for(int index = 0; index < static_cast<int>(engagement.blows.size()); ++index)
	{
		const auto & blow = engagement.blows[index];
		if(blow.role == BlowRole::OVERWATCH)
			continue;
		const bool attackers = blow.actor == engagement.attacker;
		const auto * actor = battle.battleGetStackByID(blow.actor, false);
		const auto * victim = battle.battleGetUnitByID(blow.victim);
		if(!actor || !victim)
			continue;
		const auto actorFacts = walking::engagementFacts(battle, *actor);
		if(blow.ranged ? actorFacts.hasRangedArea : actorFacts.hasMeleeArea)
		{
			auto found = std::ranges::find_if(areas, [&blow](const auto & area)
			{
				return std::get<0>(area) == blow.actor && std::get<1>(area) == blow.victim && std::get<2>(area) == blow.ranged;
			});
			if(found == areas.end())
			{
				const auto & aimedAt = attackers ? defender : attacker;
				const auto target = attackers ? aim : from;
				const auto actorPos = attackers ? from : BattleHex::INVALID;
				const auto targetPos = attackers ? defender.getPosition() : from;
				areas.emplace_back(blow.actor, blow.victim, blow.ranged, areaVictims(battle, *actor, victim, target, blow.ranged,
					actorPos, [&]
					{
						return battle.getAttackedCreatures(actor, aimedAt, target, blow.ranged, actorPos, targetPos);
					}));
				found = std::prev(areas.end());
			}
			const auto & area = std::get<3>(*found);
			const auto * spell = area.spellLike.hasValue() ? area.spellLike.toSpell() : nullptr;
			for(const auto * unit : area.units)
				if(unit->unitId() != blow.actor)
					result.push_back({.victim = unit->unitId(), .ofBlow = index,
						.immune = spell && spells::immuneToDamageOf(*spell, *unit)});
		}
		if(const int jumps = blow.ranged && !actor->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK)
			? newHorizonsConfluxCombat::stormHeraldJumps(battle, *actor) : 0; jumps > 0)
			result.push_back({.kind = ShareKind::JUMP, .ofBlow = index, .jumps = jumps});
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
