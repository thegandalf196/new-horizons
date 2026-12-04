/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <cstdint>
#include <set>
#include <stdexcept>
#include <utility>

namespace newHorizonsGovernors
{
struct DLL_LINKAGE ResearchState
{
	SpellID activeSpell = SpellID::NONE;
	int32_t daysCompleted = 0;
	std::set<SpellID> completed;

	bool operator==(const ResearchState &) const = default;
	bool empty() const
	{
		return activeSpell == SpellID::NONE && daysCompleted == 0 && completed.empty();
	}

	void validate() const
	{
		if(daysCompleted < 0 || (activeSpell == SpellID::NONE && daysCompleted != 0)
			|| (activeSpell != SpellID::NONE && activeSpell.getNum() < 0)
			|| completed.contains(activeSpell))
			throw std::runtime_error("Invalid Governor research state");
		for(const auto spell : completed)
			if(spell.getNum() < 0)
				throw std::runtime_error("Invalid completed Governor research spell");
	}

	void validateSerialization(bool supported) const
	{
		validate();
		if(!supported && !empty())
			throw std::runtime_error("Cannot discard Governor research state");
	}

	template<typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validate();
			h & activeSpell;
			h & daysCompleted;
			h & completed;
		}
		else
		{
			ResearchState candidate;
			h & candidate.activeSpell;
			h & candidate.daysCompleted;
			h & candidate.completed;
			candidate.validate();
			*this = std::move(candidate);
		}
	}
};
}
