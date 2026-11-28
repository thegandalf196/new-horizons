/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroSpellVariants.h"
#include "PossibleSpellcast.h"
#include "../../lib/spells/BattleSpellMechanics.h"
#include "../../lib/spells/NewHorizonsPurify.h"
#include "../../lib/spells/CurePhysicalAffliction.h"
#include "../../lib/spells/Problem.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsFrozen.h"
#include "../../lib/battle/NewHorizonsStun.h"
#include "../../lib/battle/NewHorizonsShadowGift.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"
#include <cmath>
#include <limits>
namespace heroSpellVariants
{
bool activationForfeitChanged(const battle::Unit & before, const battle::Unit & after)
{
	return newHorizonsFrozen::isFrozen(before) != newHorizonsFrozen::isFrozen(after)
		|| newHorizonsStun::isStunned(before) != newHorizonsStun::isStunned(after);
}
bool recoveredCreatureActivation(const std::string & kind, const battle::Unit & before, const battle::Unit & after)
{
	return !newHorizonsFrozen::isFrozen(after) && !newHorizonsStun::isStunned(after)
		&& ((kind == "frozen" && newHorizonsFrozen::isFrozen(before))
			|| (kind == "stun" && newHorizonsStun::isStunned(before)));
}

Prepared prepare(const CBattleInfoCallback & battle, const CGHeroInstance * hero, const CSpell * spell, BattleSide side)
{
	const auto & rules = battle.getBattle()->getMagicRules();
	const bool revisedArrow = newHorizonsMagic::requiresMagicArrowChargeRules(rules);
	const int32_t power = revisedArrow
		? hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER) : hero->getEffectPower(spell);
	const int maxOvercharge = newHorizonsMagic::magicArrowMaxOvercharge(
		rules, spell->getId(), power,
		newHorizonsMagic::magicArrowOverchargeModifiers(hero));
	const bool canUseSelectiveDispel = spell->getId() == SpellID::DISPEL
		&& hero->hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.selectiveDispel");
	const bool canUseTemporalField = spell->getId() == SpellID::SLOW
		&& !newHorizonsMagic::hasDistinctMassSlow(battle.getBattle()->getMagicRules())
		&& hero->hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.temporalField")
		&& !battle.battleWasTemporalFieldUsed(side);

	std::vector<int32_t> shadowGiftChoices = (spell && spell->getJsonKey() == newHorizonsShadowGift::SPELL_ID
	&& newHorizonsMagic::shadowGiftEnabled(battle.getBattle()->getMagicRules(), spell->getId()))
		? std::vector<int32_t>{10, 20, 30} : std::vector<int32_t>{0};
	return {maxOvercharge, canUseSelectiveDispel, canUseTemporalField,
		std::move(shadowGiftChoices)};
}
bool targetAdmitted(const PossibleSpellcast & ps, spells::BattleCast & cast,
	std::unique_ptr<spells::Mechanics> & mechanics)
{
	auto purify = ps.spellPurifyChoices;
	for(const auto id : ps.spellPurifyPhysicalTargets)
		purify.emplace_back(id, newHorizonsPurify::physicalPoisonChoiceID());
	cast.setPurifyChoices(purify);
	if(ps.spell->getId() == newHorizonsPurify::spellID()) mechanics = ps.spell->battleMechanics(&cast);
	spells::detail::ProblemImpl problem;
	return mechanics->canBeCastAt(ps.dest, problem);
}

std::vector<CureOutcomeGroup> expandCureOutcomes(std::vector<PossibleSpellcast> & candidates,
	const CBattleInfoCallback & battle)
{
	std::vector<PossibleSpellcast> expanded;
	std::vector<CureOutcomeGroup> groups;
	for(const auto & candidate : candidates)
	{
		const bool cure = candidate.command == HeroCommand::NONE && candidate.spell
			&& newHorizonsMagic::cureEnabled(battle.getBattle()->getMagicRules(), candidate.spell->getId());
		if(!cure || candidate.dest.size() != 1 || !candidate.dest.front().unitValue)
		{
			expanded.push_back(candidate);
			continue;
		}
		auto kinds = spells::curePhysical::eligibleKinds(battle.getBattle()->getMagicRules(),
			candidate.dest.front().unitValue);
		if(kinds.empty())
			kinds.emplace_back();
		groups.push_back({expanded.size(), kinds.size()});
		for(const auto & kind : kinds)
		{
			auto outcome = candidate;
			outcome.spellCureAffliction = SpellID::NONE;
			outcome.spellCurePhysicalAffliction.clear();
			outcome.spellCureProjectionKind = kind;
			expanded.push_back(std::move(outcome));
		}
	}
	candidates = std::move(expanded);
	return groups;
}

void combineCureOutcomes(std::vector<PossibleSpellcast> & candidates,
	const std::vector<CureOutcomeGroup> & groups)
{
	for(const auto & group : groups)
	{
		double sum = 0;
		bool complete = true;
		for(size_t index = group.first; index < group.first + group.count; ++index)
		{
			auto & candidate = candidates.at(index);
			complete &= std::isfinite(candidate.value)
				&& candidate.value > std::numeric_limits<float>::lowest() / 2
				&& !candidate.spellRunicEstimatePartial;
			sum += candidate.value;
			candidate.spellCureProjectionKind.clear();
			if(index != group.first)
				candidate.spellRunicEstimatePartial = true;
		}
		auto & action = candidates.at(group.first);
		action.spellRunicEstimatePartial = !complete;
		action.value = complete ? static_cast<float>(sum / group.count) : std::numeric_limits<float>::lowest();
	}
}

}
