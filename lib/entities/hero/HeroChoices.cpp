/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroChoices.h"
#include <limits>
#include <stdexcept>

namespace
{
int64_t integer(const JsonNode & node, int64_t minimum, int64_t maximum)
{
	if(node.getType() != JsonNode::JsonType::DATA_INTEGER || node.Integer() < minimum || node.Integer() > maximum)
		throw std::runtime_error("Invalid number in a transferred hero choice");
	return node.Integer();
}

int32_t integer32(const JsonNode & node, int64_t minimum = 0)
{
	return static_cast<int32_t>(integer(node, minimum, std::numeric_limits<int32_t>::max()));
}

JsonNode skillToJson(SecondarySkill skill)
{
	JsonNode node;
	node.String() = skill == SecondarySkill::NONE ? std::string() : SecondarySkill::encode(skill.getNum());
	return node;
}

SecondarySkill skillFromJson(const JsonNode & node)
{
	if(node.String().empty())
		return SecondarySkill::NONE;
	const auto skill = SecondarySkill::decode(node.String());
	if(skill < 0)
		throw std::runtime_error("Unknown Skill in a transferred hero choice: " + node.String());
	return SecondarySkill(skill);
}

JsonNode levelToJson(const GainedHeroLevel & level)
{
	JsonNode node;
	node["level"].Integer() = level.level;
	node["primary"].Integer() = level.primary.getNum();
	for(const int gain : level.gains)
	{
		JsonNode entry;
		entry.Integer() = gain;
		node["gains"].Vector().push_back(entry);
	}
	node["offerSeed"].Integer() = level.offerSeed;
	return node;
}

GainedHeroLevel levelFromJson(const JsonNode & node)
{
	GainedHeroLevel level;
	level.level = integer32(node["level"]);
	level.primary = PrimarySkill(static_cast<int>(integer(node["primary"], 0, GameConstants::PRIMARY_SKILLS - 1)));
	const auto & gains = node["gains"].Vector();
	if(gains.size() != level.gains.size())
		throw std::runtime_error("Invalid attributes in a transferred hero choice");
	for(size_t i = 0; i < gains.size(); ++i)
		level.gains[i] = integer32(gains[i], std::numeric_limits<int32_t>::min());
	level.offerSeed = integer32(node["offerSeed"], std::numeric_limits<int32_t>::min());
	return level;
}
}

size_t HeroChoiceQueue::count() const
{
	return (current && !current->answer ? 1 : 0) + owedPerks.size() + levels.size();
}

void HeroChoiceQueue::validate(int32_t heroLevel) const
{
	int32_t expected = heroLevel - static_cast<int32_t>(levels.size());
	if(current && (current->gained.level < 0 || current->gained.level > expected
		|| (current->kind == HeroChoiceKind::ADVANCEMENT && current->gained.level != expected)))
		throw std::runtime_error("A pending hero choice does not match the hero's level");
	for(const auto & level : levels)
		if(level.level != ++expected || level.level < 2)
			throw std::runtime_error("The hero's pending levels are not in order");
	for(const auto & owed : owedPerks)
		if(owed.skillId.empty() || owed.rank < 1 || owed.rank > 3)
			throw std::runtime_error("Invalid owed perk tier");
	if(!current && !levels.empty())
		throw std::runtime_error("Pending hero levels without an open choice");
}

JsonNode HeroChoiceQueue::toJson() const
{
	JsonNode node;
	for(const auto & level : levels)
		node["levels"].Vector().push_back(levelToJson(level));
	for(const auto & owed : owedPerks)
	{
		JsonNode entry;
		entry["skill"].String() = owed.skillId;
		entry["rank"].Integer() = owed.rank;
		node["owedPerks"].Vector().push_back(entry);
	}
	if(!current)
		return node;
	auto & choice = node["current"];
	choice["kind"].Integer() = static_cast<int>(current->kind);
	choice["gained"] = levelToJson(current->gained);
	for(const auto skill : current->skills)
		choice["skills"].Vector().push_back(skillToJson(skill));
	for(const auto & perk : current->perks)
	{
		JsonNode entry;
		entry["skill"].String() = perk.selection.skillId;
		entry["perk"].String() = perk.selection.perkId;
		entry["name"].String() = perk.name;
		entry["description"].String() = perk.description;
		entry["rank"].Integer() = perk.requiredRank;
		choice["perks"].Vector().push_back(entry);
	}
	choice["perkOfferSeed"].Integer() = current->perkOfferSeed;
	if(!current->fourOffers.empty())
		for(size_t slot = 0; slot < current->fourOffers.skills.size(); ++slot)
		{
			JsonNode entry;
			entry["skill"] = skillToJson(current->fourOffers.skills[slot]);
			entry["rank"].Integer() = current->fourOffers.targetRanks[slot];
			entry["perkSkill"].String() = current->fourOffers.perkSkills[slot];
			choice["fourOffers"].Vector().push_back(entry);
		}
	choice["rerollAvailable"].Bool() = current->rerollAvailable;
	choice["postponed"].Bool() = current->postponed;
	for(const auto skill : current->commanderSkills)
	{
		JsonNode entry;
		entry.Integer() = skill;
		choice["commanderSkills"].Vector().push_back(entry);
	}
	return node;
}

HeroChoiceQueue HeroChoiceQueue::fromJson(const JsonNode & node)
{
	HeroChoiceQueue result;
	if(node.isNull())
		return result;
	for(const auto & level : node["levels"].Vector())
		result.levels.push_back(levelFromJson(level));
	for(const auto & owed : node["owedPerks"].Vector())
		result.owedPerks.push_back({owed["skill"].String(), integer32(owed["rank"])});
	const auto & choice = node["current"];
	if(choice.isNull())
		return result;
	HeroChoice current;
	current.kind = static_cast<HeroChoiceKind>(integer(choice["kind"], 0, static_cast<int>(HeroChoiceKind::CHAMPION_CLASS)));
	current.gained = levelFromJson(choice["gained"]);
	for(const auto & skill : choice["skills"].Vector())
		current.skills.push_back(skillFromJson(skill));
	for(const auto & perk : choice["perks"].Vector())
	{
		newHorizonsHeroes::PerkOfferCandidate candidate;
		candidate.selection.skillId = perk["skill"].String();
		candidate.selection.perkId = perk["perk"].String();
		candidate.name = perk["name"].String();
		candidate.description = perk["description"].String();
		candidate.requiredRank = integer32(perk["rank"]);
		current.perks.push_back(std::move(candidate));
	}
	current.perkOfferSeed = integer(choice["perkOfferSeed"], 0, std::numeric_limits<int64_t>::max());
	const auto & slots = choice["fourOffers"].Vector();
	if(!slots.empty() && slots.size() != current.fourOffers.skills.size())
		throw std::runtime_error("Invalid four-offer level in a transferred hero choice");
	for(size_t slot = 0; slot < slots.size(); ++slot)
	{
		current.fourOffers.skills[slot] = skillFromJson(slots[slot]["skill"]);
		current.fourOffers.targetRanks[slot] = integer32(slots[slot]["rank"]);
		current.fourOffers.perkSkills[slot] = slots[slot]["perkSkill"].String();
	}
	current.rerollAvailable = choice["rerollAvailable"].Bool();
	current.postponed = choice["postponed"].Bool();
	for(const auto & skill : choice["commanderSkills"].Vector())
		current.commanderSkills.push_back(static_cast<ui32>(integer32(skill)));
	result.current = std::move(current);
	return result;
}
