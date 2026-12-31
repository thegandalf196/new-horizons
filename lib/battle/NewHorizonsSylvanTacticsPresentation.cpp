/* Part of VCMI / New Horizons. GPL v2.0 or later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSylvanTactics.h"
#include "NewHorizonsSylvanTacticsRevision.h"
#include "NewHorizonsSylvanAmbush.h"
#include "NewHorizonsSylvanTacticsV2.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "resistance/ResistanceAttackPreparation.h"
#include "../combatScripts/IDamageCalculatorScript.h"
#include "../entities/hero/NewHorizonsPerkState.h"
namespace newHorizonsSylvanTactics
{
namespace
{
constexpr std::string_view SKILL = "new-horizons:sylvanLuck";

std::string skillName(const std::optional<newHorizonsHeroes::SkillDefinition> & captured, const JsonNode & rules)
{
	if(captured) return captured->name;
	return newHorizonsHeroes::usesSylvanTactics(rules) ? "Sylvan Tactics" : "Sylvan Luck";
}

std::string rankDescription(const std::optional<newHorizonsHeroes::SkillDefinition> & captured, const JsonNode & rules, int rank)
{
	constexpr const char * ranks[] = {"basic", "advanced", "expert"};
	if(captured)
	{
		const auto & description = captured->ranks[ranks[rank - 1]]["description"];
		if(description.isString()) return description.String();
	}
	if(newHorizonsHeroes::usesSylvanTactics(rules))
		return "+" + std::to_string(rank) + " Initiative for army creatures.";
	constexpr const char * legacy[] = {
		"+1 Luck. Lucky Strike damage multiplier becomes 2.25x.",
		"+2 Luck total. Lucky Strike multiplier becomes 2.60x.",
		"+3 Luck total. Lucky Strike multiplier becomes 3.00x."};
	return legacy[rank - 1];
}
}

std::string capturedSkillName(const JsonNode & rules)
{
	return skillName(newHorizonsHeroes::perkSkill(rules, SKILL), rules);
}

std::string capturedSkillName(const newHorizonsHeroes::PerkState & state)
{
	return skillName(state.findSkill(SKILL), state.getRules());
}

std::string capturedRankDescription(const JsonNode & rules, int rank)
{
	return rank < 1 || rank > 3 ? std::string() : rankDescription(newHorizonsHeroes::perkSkill(rules, SKILL), rules, rank);
}

std::string capturedRankDescription(const newHorizonsHeroes::PerkState & state, int rank)
{
	return rank < 1 || rank > 3 ? std::string() : rankDescription(state.findSkill(SKILL), state.getRules(), rank);
}

std::vector<std::pair<std::string, int>> speedContributions(const CBattleInfoCallback & battle,
	const battle::Unit * unit)
{
	if(!ordinary(unit)) return {};
	const auto side = battle.playerToSide(battle.battleGetOwner(unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) return {};
	const auto tactics = battle.getBattle()->getSylvanLuckState(side).tactics;
	if(!tactics.enabled) return {};
	std::vector<std::pair<std::string, int>> result;
	const auto id = unit->unitId();
	if(tactics.fleetfootActive(id, 0, unit->waited()))
		result.emplace_back("Fleetfoot", SylvanTacticsState::FLEETFOOT_SPEED);
	if(tactics.redeploymentActivation == id) result.emplace_back("Quick Redeployment", SylvanTacticsState::REDEPLOYMENT_SPEED);
	if(tactics.huntTriggered) result.emplace_back("Wild Hunt", SylvanTacticsState::HUNT_SPEED);
	return result;
}
namespace
{
/// The ranged cover of a unit, one call per cover in the order the damage
/// multipliers are applied: visit(name, percent, coveringFire).
template<typename Visit>
void sylvanVisitRangedCover(const CBattleInfoCallback & battle, const battle::Unit * unit, Visit && visit)
{
	if(!ordinary(unit)) return;
	const auto side = battle.playerToSide(battle.battleGetOwner(unit));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) return;
	const auto state = battle.getBattle()->getSylvanLuckState(side);
	const auto & tactics = state.tactics;
	if(tactics.enabled && tactics.dappledCover && unit->waited()
		&& !tactics.dappledExpired.contains(unit->unitId()))
	{
		// Policy 5 covers only a Waiting stack that did not hide, with 25%.
		if(!newHorizonsSylvanAmbush::captured(newHorizonsSylvanTacticsV2::commandingHero(battle, unit)))
			visit("Dappled Cover", DAPPLED_COVER_REDUCTION_PERCENT, false);
		else if(!newHorizonsSylvanAmbush::concealed(unit))
			visit("Dappled Cover", newHorizonsSylvanAmbush::DAPPLED_COVER_PERCENT, false);
	}
	for(auto provider : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		if(battle.getBattle()->getSylvanLuckState(provider).tactics.covered.contains(unit->unitId()))
		{
			visit("Covering Fire", COVERING_FIRE_REDUCTION_PERCENT, true);
			break;
		}
}
/// Policy 4 Dappled Cover belongs to the recipient's own movement marker.
int sylvanMovementCoverPercent(const battle::Unit * unit)
{
	return ordinary(unit) ? newHorizonsSylvanTacticsRevision::dappledCoverPercent(unit) : 0;
}
}
std::vector<std::pair<std::string, int>> rangedProtectionContributions(const CBattleInfoCallback & battle,
	const battle::Unit * unit)
{
	std::vector<std::pair<std::string, int>> result;
	// The Ranged Resistance each cover gives, as the Resistance rules count it.
	sylvanVisitRangedCover(battle, unit, [&result](const char * name, int percent, bool coveringFire)
		{ result.emplace_back(name, resistance::rangedCoverBasisPoints(coveringFire, percent) / 100); });
	return result;
}
std::vector<int> rangedProtection(const CBattleInfoCallback & battle, const battle::Unit * unit)
{
	std::vector<int> result;
	sylvanVisitRangedCover(battle, unit, [&result](const char *, int percent, bool) { result.push_back(percent); });
	if(const int percent = sylvanMovementCoverPercent(unit)) result.push_back(percent);
	return result;
}
void applyRangedProtection(const CBattleInfoCallback & battle, const battle::Unit * unit, DamageAttackInfo & payload)
{
	const auto apply = [&payload](const char *, int percent, bool coveringFire)
	{
		payload.sylvanDefenseMultipliers.push_back(100 - percent);
		resistance::recordRangedCover(payload.resistanceFacts, coveringFire, percent);
	};
	sylvanVisitRangedCover(battle, unit, apply);
	if(const int percent = sylvanMovementCoverPercent(unit)) apply(nullptr, percent, false);
}
}
