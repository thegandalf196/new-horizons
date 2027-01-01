/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "UnitEffect.h"
#include "StatusHelpers.h"
#include "../../ISpellMechanics.h"
#include "../../NewHorizonsMagic.h"
#include "../../../GameLibrary.h"
#include "../../../battle/CUnitState.h"
#include "../../../battle/CBattleInfoCallback.h"
#include "../../../battle/IBattleState.h"
#include "../../../entities/hero/HardLeadershipAdmission.h"
#include "../../../mapObjects/CGHeroInstance.h"
#include "../../../texts/MetaString.h"
#include <vcmi/spells/Spell.h>

namespace spells::effects::native
{
/// The original non-unit effect has identity target transforms and no hex changes.
class SummonEffect : public Effect
{
public:
	void adjustAffectedHexes(BattleHexArray &, const Mechanics *, const Target &) const override {}
	Target filterTarget(const Mechanics *, const Target & target) const override { return target; }
	Target transformTarget(const Mechanics *, const Target &, const Target & target) const override { return target; }
protected:
	JsonNode parameters;
	void initImpl(JsonNode data) override { parameters = std::move(data); }
};
namespace summon
{
inline bool phantomCaster(const Mechanics * mechanics)
{
	const auto * unit = mechanics->getUnitCaster();
	return unit && unit->getPhantomInitialIntegrity() > 0;
}
inline const Creature * creature(const battle::Unit * unit) { return unit->creatureId().toEntity(LIBRARY); }
inline SpellEffectValue value(int64_t health, int64_t count, const Creature * type)
{
	SpellEffectValue result;
	result.hpDelta = health;
	result.unitsDelta = count;
	result.unitType = type;
	return result;
}
inline bool canonical(const Mechanics * mechanics, const std::string & name)
{
	return mechanics->usesNewHorizonsMagicV3() && mechanics->getSpell()->getJsonKey() == name;
}
inline BattleHex selectedHex(const Mechanics * mechanics, const Creature * type, const Target & target)
{
	if(!type || target.size() != 1 || !target.front().hexValue.isValid()) return BattleHex::INVALID;
	const auto hex = target.front().hexValue;
	const auto available = mechanics->battle()->getAvailableHex(type, mechanics->getCasterSide(), hex);
	return available.isValid() && available == hex ? hex : BattleHex::INVALID;
}
inline int64_t applyHardLeadershipScale(const Mechanics * mechanics, int64_t value)
{
	const auto * hero = mechanics->getHeroCaster();
	const auto * state = mechanics->battle() ? mechanics->battle()->getBattle() : nullptr;
	if(!hero || !state || !newHorizonsHeroes::hardLeadership::active(*hero))
		return value;
	const int32_t scale = newHorizonsMagic::hardLeadershipSummonSpellPercent(state->getMagicRules());
	return scale == 100 ? value : std::max<int64_t>(value > 0 ? 1 : 0, value * scale / 100);
}
/// The share by which the caster raises the Health of the creatures it summons, in percent.
inline int64_t healthRaise(const Mechanics * mechanics)
{
	const auto * hero = mechanics->getHeroCaster();
	return hero ? std::max(0, hero->valOfBonuses(BonusType::SUMMONED_CREATURE_HEALTH)) : 0;
}
/// What the raise adds to one creature of that Health, rounded up, so that small creatures gain it too.
inline int64_t healthRaiseOf(const Mechanics * mechanics, int64_t each) { return (each * healthRaise(mechanics) + 99) / 100; }
/// Health of a stack of `count` summoned creatures of `each` Health with the caster's raise.
inline int64_t raisedHealth(const Mechanics * mechanics, int64_t health, int64_t count, int64_t each)
{ return health + count * healthRaiseOf(mechanics, each); }
/// Gives a stack that was just summoned the raise. Its number of creatures stays.
void raiseHealth(const nativeEvents::Context & context, const Mechanics * mechanics, const battle::Unit & unit);
inline bool perk(const Mechanics * mechanics, const std::string & skill, const std::string & name)
{
	const auto * hero = mechanics->getHeroCaster();
	return hero && hero->hasActivePerk(skill, name);
}
}
}

namespace nativeSpells
{
std::shared_ptr<spells::effects::Effect> createRelocationEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createPhantomArmyEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createSummonEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createTimedSummonEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createDemonSummonEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createDevourEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createReanimateEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createSacrificeEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createNatureHealthEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createOrderedNatureEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createVerdantPrisonEffect(const std::string &);
std::shared_ptr<spells::effects::Effect> createTransfigureMatterEffect(const std::string &);
}
