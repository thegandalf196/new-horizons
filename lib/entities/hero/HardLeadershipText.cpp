/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HardLeadershipAdmission.h"

#include "../../mapObjects/CGHeroInstance.h"
#include "../../mapObjects/army/CStackInstance.h"
#include "../../texts/MetaString.h"

namespace newHorizonsHeroes::hardLeadership
{
namespace
{
constexpr auto PREFIX = "new-horizons.leadership.hard.";

MetaString text(const char * key)
{
	return MetaString::createFromTextID(std::string(PREFIX) + key);
}

MetaString remainderMessage(const char * key, const CGHeroInstance & hero, CreatureID creature,
	int64_t offered, int64_t accepted)
{
	auto result = text(key);
	result.replaceTextID(hero.getNameTextID());
	result.replaceNamePlural(creature);
	result.replaceTokenNumber("%ACCEPTED%", accepted);
	result.replaceTokenNumber("%OFFERED%", offered);
	result.replaceTokenNumber("%REMAIN%", offered - accepted);
	return result;
}
}

MetaString rejectionMessage(const CGHeroInstance & hero, const Verdict & verdict)
{
	const auto & stack = verdict.stack;
	MetaString result;
	switch(verdict.reason)
	{
	case Reason::ACCEPTED:
		return result;
	case Reason::CANNOT_COMMAND:
		result = text("reject.cannotCommand");
		break;
	case Reason::OVER_LIMIT:
		result = text("reject.overLimit");
		break;
	case Reason::COMPOSITION:
		result = text("reject.composition");
		break;
	case Reason::NO_SLOT:
		result = text("reject.noSlot");
		break;
	case Reason::STACK_LIMIT:
		result = text("reject.stackLimit");
		break;
	}
	result.replaceTextID(hero.getNameTextID());
	if(stack.creature.hasValue())
		result.replaceNamePlural(stack.creature);
	else
		result.replaceRawString("");
	result.replaceTokenNumber("%MAXIMUM%", stack.maximum);
	result.replaceTokenNumber("%COUNT%", stack.count);
	return result;
}

MetaString partialMessage(const CGHeroInstance & hero, CreatureID creature, int64_t offered, int64_t accepted)
{
	return remainderMessage("partial", hero, creature, offered, accepted);
}

MetaString forfeitMessage(const CGHeroInstance & hero, CreatureID creature, int64_t offered, int64_t accepted)
{
	return remainderMessage("forfeit", hero, creature, offered, accepted);
}

MetaString roomMessage(const StackLimit & destination, int64_t accepted, int64_t remainingStock)
{
	MetaString result;
	if(accepted <= 0)
	{
		result = text("room.full");
		result.replaceNamePlural(destination.creature);
		result.replaceTokenNumber("%COUNT%", destination.count);
		result.replaceTokenNumber("%MAXIMUM%", destination.maximum);
		return result;
	}
	result = text("room");
	result.replaceTokenNumber("%ACCEPTED%", accepted);
	result.replaceTokenNumber("%FINAL%", destination.count + accepted);
	result.replaceTokenNumber("%MAXIMUM%", destination.maximum);
	if(remainingStock > 0)
	{
		result.appendRawString(" ");
		if(remainingStock == 1)
			result.appendTextID(std::string(PREFIX) + "remain.one");
		else
		{
			auto remain = text("remain.many");
			remain.replaceTokenNumber("%REMAIN%", remainingStock);
			result.append(remain);
		}
	}
	return result;
}

MetaString overLimitDetail(const StackLimit & stack)
{
	auto result = text("overLimit.detail");
	result.replaceTokenNumber("%COUNT%", stack.count);
	result.replaceTokenNumber("%MAXIMUM%", stack.maximum);
	return result;
}

std::optional<MetaString> paidJoinRefusal(const CGHeroInstance & hero, const CCreatureSet & cohort, int64_t count)
{
	if(!active(hero)) return std::nullopt;
	std::vector<IntakeRow> rows;
	for(const auto & [slot, stack] : cohort.Slots())
		rows.push_back({stack->getCreatureID(), count});
	const auto plan = planIntake(hero, slotsOf(hero), rows, IntakeMode::ATOMIC, Distribution::SPREAD);
	if(plan.complete()) return std::nullopt;
	auto result = rejectionMessage(hero, plan.verdict);
	result.appendRawString(" ");
	result.appendTextID(std::string(PREFIX) + "noCharge");
	return result;
}
}
