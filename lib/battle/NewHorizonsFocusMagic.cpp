/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsFocusMagic.h"
#include "FocusMagicValueState.h"
#include "CUnitState.h"
#include "UnitHotStatsQuery.h"
#include "resistance/ResistanceCollect.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusParameters.h"

namespace newHorizonsFocusMagic
{
bool isEnchantmentRecord(const Bonus & bonus)
{
	return bonus.source == BonusSource::SPELL_EFFECT && bonus.sid.toString() == SPELL;
}

std::vector<Bonus> nativeRecords(const battle::Unit & unit)
{
	std::vector<Bonus> result;
	const auto bonuses = unit.getBonusesFrom(BonusSource::SPELL_EFFECT);
	for(const auto & bonus : *bonuses)
		if(isEnchantmentRecord(*bonus)) result.push_back(*bonus);
	return result;
}

bool isChargeMarker(const Bonus & bonus)
{
	return isEnchantmentRecord(bonus) && bonus.type == BonusType::NONE && bonus.duration == BonusDuration::ONE_BATTLE
		&& bonus.stacking == SPELL && bonus.val >= 1 && bonus.val <= MAX_CHARGES;
}

int charges(const battle::Unit & unit)
{
	return battle::hotStat(unit, battle::HotStat::FOCUS_MAGIC_CHARGES, [&unit]()
	{
		int result = 0;
		const auto bonuses = unit.getBonusesOfType(BonusType::NONE);
		for(const auto & bonus : *bonuses)
			if(isChargeMarker(*bonus)) result = std::max(result, bonus->val);
		return result;
	});
}

bool active(const battle::Unit & unit) { return charges(unit) > 0 || !nativeRecords(unit).empty(); }

bool converted(const battle::Unit & unit)
{
	if(!active(unit)) return false;
	const auto bonuses = unit.getBonusesOfType(BonusType::SHOOTER);
	for(const auto & bonus : *bonuses)
		if(isEnchantmentRecord(*bonus)) return true;
	return false;
}

std::vector<Bonus> enchantment(const battle::Unit & unit, SpellID spell, int32_t additionalRangedPercent)
{
	if(additionalRangedPercent < 0 || additionalRangedPercent > 100)
		throw std::invalid_argument("Invalid Focus Magic ranged enhancement");
	// Recasts must classify the original shooter after excluding this enchantment.
	bool nativeShooter = false;
	const auto bonuses = unit.getBonusesOfType(BonusType::SHOOTER);
	for(const auto & bonus : *bonuses)
		if(!isEnchantmentRecord(*bonus)) nativeShooter = true;
	return enchantment(nativeShooter, spell, additionalRangedPercent);
}

int rangedAttackBonusForRank(int effectLevel)
{
	if(effectLevel >= 3) return 10;
	if(effectLevel == 2) return 8;
	return 6;
}

int ammoForRank(int effectLevel)
{
	if(effectLevel >= 3) return 5;
	if(effectLevel == 2) return 4;
	return 3;
}

std::vector<Bonus> magicShotEnchantment(const battle::Unit & unit, SpellID spell, int effectLevel)
{
	return magicShotEnchantment(unit, spell, effectLevel, rangedAttackBonusForRank(effectLevel));
}

std::vector<Bonus> magicShotEnchantment(const battle::Unit & unit, SpellID spell, int effectLevel, int rangedAttack)
{
	bool nativeShooter = false;
	for(const auto bonuses = unit.getBonusesOfType(BonusType::SHOOTER); const auto & bonus : *bonuses)
		if(!isEnchantmentRecord(*bonus)) nativeShooter = true;
	bool alreadyMagicShot = false;
	for(const auto bonuses = unit.getBonusesOfType(BonusType::MAGIC_SHOT); const auto & bonus : *bonuses)
		if(!isEnchantmentRecord(*bonus)) alreadyMagicShot = true;
	bool hasRange = false;
	for(const auto bonuses = unit.getBonusesOfType(BonusType::LIMITED_SHOOTING_RANGE); const auto & bonus : *bonuses)
		if(!isEnchantmentRecord(*bonus)) hasRange = true;

	std::vector<Bonus> result;
	const auto make = [&](BonusType type, int32_t val, BonusSubtypeID subtype = {},
		BonusLimitEffect range = BonusLimitEffect::NO_LIMIT)
	{
		Bonus b(BonusDuration::ONE_BATTLE, type, BonusSource::SPELL_EFFECT, val, BonusSourceID(spell), subtype);
		b.stacking = SPELL;
		b.effectRange = range;
		return b;
	};

	result.push_back(make(BonusType::PRIMARY_SKILL, rangedAttack,
		BonusSubtypeID(PrimarySkill::ATTACK), BonusLimitEffect::ONLY_DISTANCE_FIGHT));
	result.push_back(make(BonusType::SHOTS, ammoForRank(effectLevel)));
	if(!nativeShooter)
		result.push_back(make(BonusType::SHOOTER, 1));
	if(!nativeShooter || !hasRange)
		result.push_back(make(BonusType::LIMITED_SHOOTING_RANGE, DEFAULT_RANGE));
	{
		auto ms = make(BonusType::MAGIC_SHOT, 1);
		ms.customIconPath = ImagePath::builtin("NH_ability_magic_shot.png");
		ms.description.appendRawString(alreadyMagicShot
			? "{Superior Magic Shot}\nMagic Shot with +15% Magic Penetration."
			: "{Magic Shot}\nShots deal magical damage against Magic Resistance.");
		result.push_back(std::move(ms));
	}
	if(alreadyMagicShot)
	{
		auto pen = make(BonusType::RESISTANCE_PENETRATION, SUPERIOR_MAGIC_PENETRATION_BP,
			resistance::subtypeFor(resistance::Kind::MAGIC));
		pen.customIconPath = ImagePath::builtin("NH_ability_magic_shot.png");
		pen.description.appendRawString("Superior Magic Shot: +15% Magic Penetration.");
		result.push_back(std::move(pen));
	}
	return result;
}

int spentShotsAfterCast(const battle::Unit & unitBeforeCast)
{
	int granted = 0;
	for(const auto & record : nativeRecords(unitBeforeCast))
		if(record.type == BonusType::SHOTS) granted += record.val;
	const auto state = unitBeforeCast.acquireState();
	const int own = std::max(0, state->shots.total() - granted);
	const int ownLeft = std::clamp(state->shots.available() - granted, 0, own);
	return own - ownLeft;
}

Consumption consume(const battle::Unit & unit)
{
	const int remaining = charges(unit);
	if(remaining <= 0) return {};
	return consumeRecords(nativeRecords(unit), remaining);
}
}
