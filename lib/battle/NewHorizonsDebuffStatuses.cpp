/*
 * NewHorizonsDebuffStatuses.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "NewHorizonsDebuffStatuses.h"

#include "Unit.h"
#include "CUnitState.h"
#include "NewHorizonsOffense.h"
#include "NewHorizonsSerpentsEmbrace.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusSelector.h"
#include "../GameLibrary.h"
#include "../GameConstants.h"
#include "../json/JsonBonus.h"
#include "../spells/CSpell.h"
#include <vcmi/spells/Service.h>

#include <algorithm>
#include <array>
#include <set>
#include <stdexcept>

namespace newHorizonsDebuffStatuses
{
namespace
{
bool tagged(const Bonus & bonus)
{
	return std::ranges::find(bonus.statusTags, BonusStatusTag::DEBUFF) != bonus.statusTags.end();
}

const CSpell * sourceSpell(const Bonus & bonus)
{
	if(bonus.source != BonusSource::SPELL_EFFECT || !LIBRARY || !LIBRARY->spells())
		return nullptr;
	const auto id = bonus.sid.as<SpellID>();
	if(!id.hasValue())
		return nullptr;
	const CSpell * result = nullptr;
	LIBRARY->spells()->forEach([&](const spells::Spell * spell, bool & stop)
	{
		if(spell->getId() == id)
		{
			result = dynamic_cast<const CSpell *>(spell);
			stop = true;
		}
	});
	return result;
}

void registeredIdentities(const JsonNode & node, const Bonus & legacy, std::set<std::string> & result)
{
	if(node.isStruct())
	{
		// Inspect only authored Bonus objects, not spell polarity or arbitrary
		// negative values. The typed component survives historical scaling.
		if(!node["type"].isNull() && !node["statusIdentity"].isNull())
		{
			const auto authored = JsonUtils::parseBonus(node);
			if(authored && tagged(*authored) && authored->hasValidStatusMetadata()
				&& !authored->statusIdentity.empty() && authored->type == legacy.type
				&& authored->subtype == legacy.subtype)
				result.insert(authored->statusIdentity);
		}
		for(const auto & [name, child] : node.Struct())
			registeredIdentities(child, legacy, result);
	}
	else if(node.isVector())
		for(const auto & child : node.Vector())
			registeredIdentities(child, legacy, result);
}

struct ProducerComponent
{
	const char * spell;
	BonusType type;
	const char * subtype = "";
};

// Authored runtime components have no Bonus template in registered spell JSON.
// Keep this producer metadata beside the native stamping API, not a consumer
// spell-name counting whitelist. All lookups require typed SPELL_EFFECT IDs and
// the exact emitted component type/subtype. Lua producers emit these same IDs.
constexpr std::array PRODUCER_COMPONENTS{
	ProducerComponent{"new-horizons:hexOfPain", BonusType::COMBAT_EVENT_TRIGGER, "core:hexOfPain"},
	ProducerComponent{"new-horizons:plague", BonusType::COMBAT_EVENT_TRIGGER, "core:plagueStatus"},
	ProducerComponent{"new-horizons:soulChain", BonusType::COMBAT_EVENT_TRIGGER, "core:soulChainStatus"},
	ProducerComponent{"new-horizons:frailty", BonusType::PRIMARY_SKILL, "defence"},
	ProducerComponent{"new-horizons:doom", BonusType::GENERAL_ATTACK_REDUCTION},
	ProducerComponent{"new-horizons:doom", BonusType::STACKS_SPEED},
	ProducerComponent{"new-horizons:doom", BonusType::STACKS_INITIATIVE},
	ProducerComponent{"new-horizons:doom", BonusType::MORALE},
	ProducerComponent{"new-horizons:puppetMaster", BonusType::PUPPET_MASTER_CONTROL},
	ProducerComponent{"core:forgetfulness", BonusType::CREATURE_ABILITY_SUPPRESSION},
	ProducerComponent{"core:misfortune", BonusType::FAVORABLE_CREATURE_CHANCE_MULTIPLIER_BASIS_POINTS},
	ProducerComponent{"core:slow", BonusType::STACKS_INITIATIVE}
};

/// True when spell data holds a timed effect: a bonus lasting N_TURNS or a timed battle effect.
bool declaresTimedEffect(const JsonNode & node)
{
	if(node.isStruct())
	{
		const auto & type = node["type"];
		if(type.isString() && (type.String() == "timed" || type.String() == "core:timed"))
			return true;
		const auto & duration = node["duration"];
		if(duration.isString() && duration.String() == "N_TURNS")
			return true;
		if(duration.isVector() && std::ranges::any_of(duration.Vector(), [](const JsonNode & entry) { return entry.isString() && entry.String() == "N_TURNS"; }))
			return true;
		return std::ranges::any_of(node.Struct(), [](const auto & entry) { return declaresTimedEffect(entry.second); });
	}
	if(node.isVector())
		return std::ranges::any_of(node.Vector(), [](const JsonNode & entry) { return declaresTimedEffect(entry); });
	return false;
}

std::string runtimeIdentity(const Bonus & bonus, const CSpell * spell)
{
	if(!spell || bonus.source != BonusSource::SPELL_EFFECT || bonus.sid.as<SpellID>() != spell->getId())
		return {};
	for(const auto & component : PRODUCER_COMPONENTS)
	{
		if(bonus.type != component.type)
			continue;
		const auto * registered = LIBRARY->spells()->getByName(component.spell);
		if(!registered || registered->getId() != spell->getId())
			continue;
		BonusSubtypeID subtype;
		if(component.type == BonusType::COMBAT_EVENT_TRIGGER)
			subtype = ScriptID(ScriptID::decode(component.subtype));
		else if(component.type == BonusType::PRIMARY_SKILL)
			subtype = PrimarySkill(PrimarySkill::DEFENSE);
		if(bonus.subtype == subtype)
			return spell->getJsonKey();
	}
	return {};
}

}

void applyProducerMetadata(Bonus & bonus)
{
	if(bonus.hasStatusMetadata())
		return;
	const auto identity = runtimeIdentity(bonus, sourceSpell(bonus));
	if(!identity.empty())
	{
		bonus.statusTags = {BonusStatusTag::DEBUFF};
		bonus.statusIdentity = identity;
	}
}

StatusSnapshot snapshot(const battle::Unit & unit)
{
	std::set<std::string> distinct;
	const auto bonuses = unit.getBonuses(Selector::all);
	if(bonuses)
		for(const auto & bonus : *bonuses)
		{
			if(!bonus)
				continue;
			if(!bonus->hasValidStatusMetadata())
				throw std::invalid_argument("Invalid authored status metadata");
			if(tagged(*bonus) && !bonus->statusIdentity.empty())
			{
				// Independent Naga sources have separate lifetimes, but one debuff kind.
				distinct.insert(newHorizonsSerpentsEmbrace::sourceId(*bonus)
					? "serpentsEmbrace" : bonus->statusIdentity);
				continue;
			}
			if(newHorizonsOffense::isNoQuarterBonus(bonus.get()))
			{
				distinct.insert(newHorizonsOffense::NO_QUARTER);
				continue;
			}
			const auto * spell = sourceSpell(*bonus);
			std::set<std::string> authored;
			const auto runtime = runtimeIdentity(*bonus, spell);
			if(!runtime.empty())
				authored.insert(runtime);
			if(spell)
				for(int rank = 0; rank < GameConstants::SPELL_SCHOOL_LEVELS; ++rank)
				{
					const auto & level = spell->getLevelInfo(rank);
					registeredIdentities(level.effects, *bonus, authored);
					registeredIdentities(level.cumulativeEffects, *bonus, authored);
					registeredIdentities(level.battleEffects, *bonus, authored);
				}
			distinct.insert(authored.begin(), authored.end());
			if(tagged(*bonus) && authored.empty())
				// Historical tag-only records were legal. Group their components by
				// typed source, without inventing a status from raw type/sign/duration.
				distinct.insert(spell ? spell->getJsonKey() : "legacy:"
					+ std::to_string(static_cast<int>(bonus->source)) + ":" + bonus->sid.toString());
		}

	// This physical affliction is already represented by authoritative typed
	// unit state rather than a Bonus. Its producer owns the Poison identity;
	// sharing that identity with tagged Poison bonuses prevents double counting.
	const auto state = unit.acquireState();
	if(state && state->physicalPoisonBaseDamage > 0 && state->physicalPoisonActivationsRemaining > 0)
		distinct.insert(POISON_IDENTITY);

	return {{distinct.begin(), distinct.end()}};
}

std::vector<std::string> hostileTimedSpellKeys()
{
	std::set<std::string> keys;
	if(!LIBRARY || !LIBRARY->spells())
		return {};
	LIBRARY->spells()->forEach([&keys](const spells::Spell * entity, bool &)
	{
		const auto * spell = dynamic_cast<const CSpell *>(entity);
		if(!spell || !spell->isNegative() || !spell->isMagical())
			return;
		const auto & key = spell->getJsonKey();
		if(!key.starts_with("core:") && !key.starts_with("new-horizons:"))
			return;
		for(int rank = 0; rank < GameConstants::SPELL_SCHOOL_LEVELS; ++rank)
		{
			const auto & level = spell->getLevelInfo(rank);
			if(declaresTimedEffect(level.effects) || declaresTimedEffect(level.cumulativeEffects) || declaresTimedEffect(level.battleEffects))
			{
				keys.insert(spell->getJsonKey());
				return;
			}
		}
	});
	for(const auto & component : PRODUCER_COMPONENTS)
		keys.insert(component.spell);
	return {keys.begin(), keys.end()};
}
}
