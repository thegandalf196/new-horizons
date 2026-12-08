/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "FirstAidTreatment.h"
#include "NewHorizonsSupportEquipment.h"
#include "NewHorizonsCartEffects.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "Unit.h"
#include "PhysicalAffliction.h"
#include "SpellGroupChronology.h"
#include "../spells/NewHorizonsPurify.h"
#include "../bonuses/BonusList.h"
#include <set>
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../entities/hero/CompiledPerkCatalogue.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../entities/hero/NewHorizonsHerbalSurgeon.h"
#include "../entities/hero/NewHorizonsQuartermaster.h"
#include "../mapObjects/CGHeroInstance.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <limits>
namespace newHorizonsEquipment
{
bool usesSharedTentTreatment(const CGHeroInstance * hero)
{
	if(!hero)
		return false;
	const auto * catalogue = hero->getPerkState().compiledCatalogue();
	return manufacture(hero, ArtifactPosition::MACH3) != FactionID::NONE
		|| (catalogue && (catalogue->find("new-horizons:warMachines", "new-horizons:warMachines.triage")
			|| catalogue->skill("new-horizons:quartermaster")));
}


int tentScaling(const CGHeroInstance * hero)
{
	return newHorizonsQuartermaster::tentSupply(hero);
}

int tentMagicalCleanseLimit(int supply)
{
	// Hospitaller Pavilion: one group at Supply 25, two at Supply 60 (Expert Quartermaster).
	return supply >= 60 ? 2 : supply >= 25 ? 1 : 0;
}

TentCleansePlan tentIntrinsicCleanse(const CBattleInfoCallback & battle,
	const battle::Unit * healer, const battle::Unit * patient)
{
	TentCleansePlan result;
	if(!eligibleTentPatient(battle, healer, patient) || battle.battleGetActivationOutputPercent(healer) != 100)
		return result;
	const auto * hero = battle.battleGetOwnerHero(healer);
	const auto faction = manufacture(hero, ArtifactPosition::MACH3);
	if(faction == FactionID::FORTRESS)
	{
		for(const auto & affliction : physicalAfflictions::enumerate(*patient))
			if(affliction.kind == "poison")
			{
				result.storedPoison |= affliction.storedPoison;
				const auto removed = physicalAfflictions::removalPlan(*patient, affliction);
				result.removed.insert(result.removed.end(), removed.begin(), removed.end());
			}
	}
	if(faction == FactionID::CASTLE)
	{
		const int count = tentMagicalCleanseLimit(tentScaling(hero));
		const auto eligible = newHorizonsPurify::eligibleSpellEffectGroups(battle.getBattle()->getMagicRules(), patient);
		std::set<SpellID> selected;
		const auto effects = battle.getBattle()->getLocalSpellEffects(patient->unitId());
		for(const auto spell : battle::spellGroupsOldestFirst(effects))
		{
			if(selected.size() >= count || selected.contains(spell)
				|| !vstd::contains(eligible, spell)
				|| !newHorizonsPurify::isMagicalSpellEffectGroup(patient, spell))
				continue;
			selected.insert(spell);
			const auto removed = newHorizonsPurify::spellEffectGroupBonuses(patient, spell);
			result.removed.insert(result.removed.end(), removed.begin(), removed.end());
		}
	}
	return result;
}

int64_t tentRawTreatment(FactionID faction, int siege, int outputPercent, bool royalSupply, bool halfLiving, int specialtyPercent)
{
	if(faction.getNum() < 0 || faction.getNum() >= 9 || siege < 0 || outputPercent < 0 || outputPercent > 100
		|| specialtyPercent < 0 || specialtyPercent > 1250)
		throw std::invalid_argument("Invalid faction Tent output inputs");
	constexpr std::array<int, 9> bases{40, 35, 32, 28, 30, 30, 42, 38, 34};
	constexpr std::array<int, 9> slopesTenths{20, 21, 20, 18, 20, 20, 17, 20, 21};
	const int base = bases.at(faction.getNum());
	// Keep direct specialty and Wagon on separate branches until the final floor.
	int64_t numerator = (int64_t{base} * 10 + int64_t{slopesTenths.at(faction.getNum())} * siege)
		* 10 * (100 + specialtyPercent);
	if(royalSupply)
		numerator += int64_t{base} * (1500LL + 25LL * siege);
	const int64_t denominator = 10000LL * (halfLiving ? 2 : 1) * 100;
	return numerator * outputPercent / denominator;
}
int64_t tentPoolWithCasualtyBonus(int64_t pool, int64_t survivingWounds, int bonusPercent)
{
	if(pool < 0 || survivingWounds < 0 || bonusPercent < 0 || bonusPercent > 75)
		throw std::invalid_argument("Invalid Tent treatment pool");
	const int64_t remainder = pool - std::min(pool, survivingWounds);
	const int64_t extra = remainder / 100 * bonusPercent + remainder % 100 * bonusPercent / 100;
	return pool > std::numeric_limits<int64_t>::max() - extra
		? std::numeric_limits<int64_t>::max() : pool + extra;
}
int tentDirectTreatmentPercent(const CGHeroInstance * hero, FactionID faction, bool wounded)
{
	int percent = newHorizonsHeroes::tentCreatureHealingPercent(hero) + embalmerTreatmentPercent(hero, faction);
	const auto gem = hero
		? hero->getDruidSpecialtyRules(newHorizonsHeroes::DruidSpecialtyKind::RESTORATIVE_SORCERESS) : std::nullopt;
	if(gem && wounded)
		percent += newHorizonsHeroes::druidSpecialtyPercent(hero->level, gem->restorativeSorceress);
	return percent;
}
std::optional<int64_t> typedTentOutput(const CGHeroInstance * hero,
	int outputPercent, bool creatureTreatment, const battle::Unit * target, const CBattleInfoCallback * battle)
{
	const auto faction = manufacture(hero, ArtifactPosition::MACH3);
	if(faction == FactionID::NONE)
		return std::nullopt;
	const int siege = tentScaling(hero);
	const bool supply = creatureTreatment && (battle ? newHorizonsCartEffects::equipped(*battle, hero, FactionID::CASTLE)
		: newHorizonsCartEffects::equipped(hero, FactionID::CASTLE));
	const bool half = creatureTreatment && target && faction == FactionID::NECROPOLIS
		&& !target->hasBonusOfType(BonusType::UNDEAD);
	const int specialty = creatureTreatment
		? tentDirectTreatmentPercent(hero, faction, target && target->getSurvivingMissingHealth() > 0) : 0;
	return tentRawTreatment(faction, siege, outputPercent, supply, half, specialty);
}
bool eligibleTentPatient(const CBattleInfoCallback & battle,
	const battle::Unit * healer, const battle::Unit * patient)
{
	if(!healer || !healer->isFirstAidTent() || !healer->alive()
		|| !patient || !patient->alive() || !patient->isValidTarget(false)
		|| patient->isTurret() || patient->hasBonusOfType(BonusType::SIEGE_WEAPON)
		|| patient->isClone() || patient->getPhantomInitialIntegrity() > 0
		|| healer->unitSide() != patient->unitSide()
		|| !battle.battleMatchActionController(healer, patient, true))
		return false;
	const auto faction = manufacture(battle.battleGetOwnerHero(healer), ArtifactPosition::MACH3);
	return faction != FactionID::NECROPOLIS || patient->hasBonusOfType(BonusType::UNDEAD)
		|| patient->isLiving();
}
}
