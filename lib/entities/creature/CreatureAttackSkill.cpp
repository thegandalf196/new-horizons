/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CreatureAttackSkill.h"

#include "../../CCreatureHandler.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/CBonusSystemNode.h"
#include "../../bonuses/IBonusBearer.h"
#include "../../json/JsonNode.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace creatureAttackSkill
{
namespace
{
BonusLimitEffect rangeOf(bool ranged)
{
	return ranged ? BonusLimitEffect::ONLY_DISTANCE_FIGHT : BonusLimitEffect::ONLY_MELEE_FIGHT;
}

CSelector anyAttack()
{
	return Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::ATTACK));
}

CSelector inMode(bool ranged)
{
	return anyAttack().And(Selector::effectRange()(BonusLimitEffect::NO_LIMIT).Or(Selector::effectRange()(rangeOf(ranged))));
}

void setBaseBonus(CBonusSystemNode & definition, CreatureID creature, bool ranged, int32_t amount)
{
	const auto own = anyAttack().And(Selector::source(BonusSource::CREATURE_ABILITY, BonusSourceID(creature)))
		.And(Selector::effectRange()(rangeOf(ranged))).And(Selector::valueType(BonusValueType::BASE_NUMBER));
	BonusList existing;
	definition.getExportedBonusList().getBonuses(existing, own);
	if(!existing.empty())
	{
		existing[0]->val = amount;
		return;
	}
	auto added = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::CREATURE_ABILITY,
		amount, BonusSourceID(creature), BonusSubtypeID(PrimarySkill::ATTACK), BonusValueType::BASE_NUMBER);
	added->effectRange = rangeOf(ranged);
	definition.addNewBonus(added);
}
}

const CSelector & selector(bool ranged)
{
	static const CSelector melee = inMode(false);
	static const CSelector distance = inMode(true);
	return ranged ? distance : melee;
}

const std::string & cachingKey(bool ranged)
{
	static const std::string melee = "creatureAttackSkill_melee";
	static const std::string distance = "creatureAttackSkill_ranged";
	return ranged ? distance : melee;
}

int32_t value(const IBonusBearer & bearer, bool ranged)
{
	return bearer.valOfBonuses(selector(ranged), cachingKey(ranged));
}

Base baseFromJson(const JsonNode & creature)
{
	const auto resolve = [&](const char * specific)
	{
		const auto & chosen = creature[specific].isNull() ? creature["attack"] : creature[specific];
		return static_cast<int32_t>(chosen.Integer());
	};
	return {resolve("meleeAttack"), resolve("rangedAttack")};
}

void setBase(CBonusSystemNode & definition, CreatureID creature, const Base & base)
{
	setBaseBonus(definition, creature, false, base.melee);
	setBaseBonus(definition, creature, true, base.ranged);
}

int32_t base(const CBonusSystemNode & definition, bool ranged)
{
	static const CSelector melee = selector(false).And(Selector::sourceTypeSel(BonusSource::CREATURE_ABILITY));
	static const CSelector distance = selector(true).And(Selector::sourceTypeSel(BonusSource::CREATURE_ABILITY));
	return definition.getExportedBonusList().valOfBonuses(ranged ? distance : melee);
}
}

int32_t CCreature::getBaseMeleeAttack() const
{
	return creatureAttackSkill::base(*this, false);
}

int32_t CCreature::getBaseRangedAttack() const
{
	return creatureAttackSkill::base(*this, true);
}

VCMI_LIB_NAMESPACE_END
