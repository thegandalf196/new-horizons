/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellGroupChronology.h"
#include "IBattleState.h"
#include "Unit.h"
#include "NewHorizonsSupportEquipment.h"
#include "StackEffectRemoval.h"
#include "tentActions/TentActionRules.h"
#include "../networkPacks/SetStackEffect.h"
#include <algorithm>
#include <limits>
#include <map>
#include <stdexcept>
#include <tuple>

namespace battle
{
namespace
{
using Ages = std::map<SpellID, int64_t>;
Ages ages(const std::vector<Bonus> & effects)
{
	Ages result;
	for(const auto & effect : effects)
	{
		if(effect.source != BonusSource::SPELL_EFFECT) continue;
		if(effect.spellApplicationOrder < 0)
			throw std::runtime_error("Invalid spell-group application chronology");
		const auto spell = effect.sid.as<SpellID>();
		const auto [entry, inserted] = result.emplace(spell, effect.spellApplicationOrder);
		if(!inserted) entry->second = std::min(entry->second, effect.spellApplicationOrder);
	}
	return result;
}
}
std::vector<SpellID> spellGroupsOldestFirst(const std::vector<Bonus> & effects)
{
	const auto grouped = ages(effects);
	std::vector<SpellID> result;
	for(const auto & [spell, age] : grouped) result.push_back(spell);
	std::ranges::sort(result, [&](SpellID a, SpellID b)
	{
		return std::tuple{grouped.at(a), a.getNum()} < std::tuple{grouped.at(b), b.getNum()};
	});
	return result;
}
void stampSpellGroupChronology(const IBattleState & state, SetStackEffect & packet)
{
	if(packet.toAdd.empty() && packet.toUpdate.empty()) return;
	// Only the Arcane Ward Tent reads chronology; other battles introduce none.
	if(tentActions::kindOf(newHorizonsEquipment::manufacture(state.getSideHero(BattleSide::ATTACKER), ArtifactPosition::MACH3)) != tentActions::Kind::ARCANE_WARD
		&& tentActions::kindOf(newHorizonsEquipment::manufacture(state.getSideHero(BattleSide::DEFENDER), ArtifactPosition::MACH3)) != tentActions::Kind::ARCANE_WARD)
		return;
	for(const auto * changes : {&packet.toUpdate, &packet.toAdd})
		for(const auto & [id, incoming] : *changes)
			for(const auto & effect : incoming)
				if(effect.spellApplicationOrder < 0 || (effect.spellApplicationOrder != 0 && effect.source != BonusSource::SPELL_EFFECT))
					throw std::runtime_error("Invalid incoming spell-group chronology");
	std::map<uint32_t, Ages> retained;
	// Shared ordinals remain comparable when full effect records cross recipients.
	int64_t maximum = 0;
	for(const auto * unit : state.getUnitsIf([](const Unit *) { return true; }))
		for(const auto & effect : state.getLocalSpellEffects(unit->unitId()))
			maximum = std::max(maximum, effect.spellApplicationOrder);
	if(maximum == std::numeric_limits<int64_t>::max())
		throw std::runtime_error("Spell-group chronology exhausted");
	const auto next = maximum + 1;
	for(auto * changes : {&packet.toUpdate, &packet.toAdd})
		for(auto & [id, incoming] : *changes)
		{
			if(retained.contains(id)) continue;
			auto local = state.getLocalSpellEffects(id);
			for(const auto & [removedId, removed] : packet.toRemove)
				if(removedId == id)
					std::erase_if(local, [&](const Bonus & effect)
					{
						return std::ranges::any_of(removed, [&](const Bonus & removal)
						{
							return matchesStackEffectRemoval(removal, effect);
						});
					});
			retained.emplace(id, ages(local));
		}
	// All reads/validation precede rewriting the packet or mutating recipients.
	for(auto * changes : {&packet.toUpdate, &packet.toAdd})
		for(auto & [id, incoming] : *changes)
			for(auto & effect : incoming)
				if(effect.source == BonusSource::SPELL_EFFECT)
				{
					const auto group = retained.at(id).find(effect.sid.as<SpellID>());
					effect.spellApplicationOrder = group == retained.at(id).end() ? next : group->second;
				}
}
}
