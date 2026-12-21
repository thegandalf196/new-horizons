/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "UnitEffect.h"
#include "StatusHelpers.h"
#include "../../ISpellMechanics.h"
#include "../../../battle/CBattleInfoCallback.h"
#include "../../../battle/NewHorizonsBeasts.h"
#include "../../../battle/Unit.h"
#include "../../../GameLibrary.h"
#include "../../../CCreatureHandler.h"
#include "../../../battle/CUnitState.h"
#include "../../../scripting/ScriptTypeDescription.h"
#include "../../../texts/MetaString.h"

namespace spells::effects::native
{
namespace
{
/// Cannibalism's action: the casting Gnolls eat one organic corpse (hazardousBeasts::devourGain)
/// and the corpse leaves the battlefield, like the bodies Pit Lords turn into demons.
class Devour final : public UnitEffect
{
	static const battle::Unit * gnolls(const Mechanics * mechanics)
	{
		const auto * caster = mechanics->getUnitCaster();
		return caster && caster->alive() ? caster : nullptr;
	}
	/// The corpse aimed at: the unit itself, or the dead stack on the aimed hex (the cursor aims
	/// at hexes).
	static const battle::Unit * corpseAt(const Mechanics * mechanics, const Target & target)
	{
		if(target.size() != 1)
			return nullptr;
		if(target.front().unitValue)
			return target.front().unitValue;
		const auto hex = target.front().hexValue;
		if(!hex.isValid())
			return nullptr;
		const auto dead = mechanics->battle()->battleGetUnitsIf([&hex](const battle::Unit * unit)
		{
			return unit->isDead() && unit->coversPos(hex);
		});
		return dead.empty() ? nullptr : dead.front();
	}
	bool targetValid(const Mechanics * mechanics, const Target & target) const
	{
		return isValidTarget(mechanics, corpseAt(mechanics, target));
	}
protected:
	bool isValidTarget(const Mechanics * mechanics, const battle::Unit * unit) const override
	{
		const auto * eater = gnolls(mechanics);
		return eater && unit && hazardousBeasts::devourable(*mechanics->battle(), *unit)
			&& hazardousBeasts::devourGain(*eater, *unit).health > 0;
	}
public:
	bool applicableGeneral(Problem & problem, const Mechanics * mechanics) const override
	{
		if(!gnolls(mechanics))
			return status::reject(mechanics, &problem);
		const auto corpses = mechanics->battle()->battleGetUnitsIf([](const battle::Unit * unit) { return unit->isDead(); });
		for(const auto * corpse : corpses)
			if(isValidTarget(mechanics, corpse))
				return true;
		return status::reject(mechanics, &problem);
	}
	bool applicableTarget(Problem & problem, const Mechanics * mechanics, const Target & target) const override
	{
		return targetValid(mechanics, target) || status::reject(mechanics, &problem);
	}
	Target transformTarget(const Mechanics * mechanics, const Target & aim, const Target &) const override
	{
		const auto * corpse = corpseAt(mechanics, aim);
		return corpse ? Target{battle::Destination(corpse)} : Target{};
	}
	SpellEffectValue getHealthChange(const Mechanics * mechanics, const Target & target) const override
	{
		SpellEffectValue result;
		if(!targetValid(mechanics, target))
			return result;
		const auto * eater = gnolls(mechanics);
		const auto gain = hazardousBeasts::devourGain(*eater, *corpseAt(mechanics, target));
		result.hpDelta = gain.health;
		result.unitsDelta = gain.returned;
		result.unitType = eater->creatureId().toEntity(LIBRARY);
		return result;
	}
	void apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const override
	{
		if(!targetValid(mechanics, target))
			return;
		const auto * eater = gnolls(mechanics);
		const auto * corpse = corpseAt(mechanics, target);
		const nativeEvents::Context context{*server, *mechanics->battle(), nullptr, nullptr, parameters, {}};
		const int32_t before = eater->getCount();
		const auto [healed, restored] = nativeEvents::heal(context, *eater,
			hazardousBeasts::devourHealth(*eater, *corpse), EHealLevel::RESURRECT, EHealPower::PERMANENT);
		// Eaten remains can not be raised after the battle either: Necromancy skips unusable
		// remains, while the casualties still count (Survival of the Fittest keeps its own fallen).
		auto remains = corpse->acquireState();
		remains->editHealth()->destroyAllRemains();
		nativeEvents::changeUnit(context, *remains);
		nativeEvents::removeUnit(context, *corpse);

		MetaString line;
		line.appendRawString(before == 1 ? "Cannibalism: %s devours the fallen %s and regains " : "Cannibalism: %s devour the fallen %s and regain ");
		eater->addNameReplacement(line, before);
		corpse->addNameReplacement(line, 2);
		line.appendNumber(healed);
		line.appendRawString(" Health");
		if(restored > 0)
		{
			line.appendRawString(", ");
			line.appendNumber(restored);
			line.appendRawString(" of them back on their feet");
		}
		line.appendRawString(".");
		nativeEvents::log(context, line);
	}
};
}
}

namespace nativeSpells
{
std::shared_ptr<spells::effects::Effect> createDevourEffect(const std::string & path)
{
	if(path == "spells/devour") return std::make_shared<spells::effects::native::Devour>();
	return {};
}
}
