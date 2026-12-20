/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "JsonBonusMetadata.h"
#include "JsonNode.h"
#include "../GameLibrary.h"
#include "../bonuses/Bonus.h"
#include "../battle/CreatureAbility.h"
#include "../battle/resistance/ResistanceValue.h"
#include "../modding/IdentifierStorage.h"
#include <algorithm>
#include <stdexcept>

namespace
{
/// Runs once the bonus type is resolved; value type and effect range are
/// already parsed. A Resistance bonus that breaks the value contract is
/// reported to the mod author and dropped, so it can not be mis-summed.
void refuseUncountedResistanceBonus(const JsonNode & ability, Bonus * bonus)
{
	LIBRARY->identifiers()->requestIdentifier("bonus", ability["type"], [bonus, scope = ability.getModScope(), config = ability.toCompactString()](si32 type)
	{
		const auto resolved = static_cast<BonusType>(type);
		if(resolved != BonusType::RESISTANCE && resolved != BonusType::RESISTANCE_PENETRATION)
			return;
		const auto violation = resistance::contractViolation(bonus->valType, bonus->effectRange);
		if(violation.empty())
			return;
		logMod->error("Mod '%s': bonus refused, %s. Config: '%s'", scope, violation, config);
		bonus->type = BonusType::NONE;
	});
}
}

void JsonUtils::parseBonusMetadata(const JsonNode & ability, Bonus * bonus)
{
	refuseUncountedResistanceBonus(ability, bonus);
	const JsonNode * value = &ability["appliedByEnemy"];
	if(!value->isNull())
	{
		if(value->getType() != JsonNode::JsonType::DATA_BOOL)
			throw std::runtime_error("Bonus appliedByEnemy provenance must be boolean");
		bonus->appliedByEnemy = value->Bool();
	}

	value = &ability["spellCasterOwner"];
	if(!value->isNull())
	{
		if(value->getType() != JsonNode::JsonType::DATA_INTEGER)
			throw std::runtime_error("Bonus spellCasterOwner provenance must be an integer player-color ID");
		const auto ownerValue = value->Integer();
		if(ownerValue < PlayerColor::CANNOT_DETERMINE.getNum()
			|| ownerValue >= PlayerColor::PLAYER_LIMIT_I
			|| !Bonus::isValidSpellCasterOwner(PlayerColor(static_cast<si32>(ownerValue))))
			throw std::runtime_error("Bonus spellCasterOwner provenance is not a supported player color");
		bonus->spellCasterOwner = PlayerColor(static_cast<si32>(ownerValue));
	}

	value = &ability["spellApplicationOrder"];
	if(!value->isNull())
	{
		if(value->getType() != JsonNode::JsonType::DATA_INTEGER || value->Integer() < 0
			|| (value->Integer() != 0 && bonus->source != BonusSource::SPELL_EFFECT))
			throw std::runtime_error("Invalid spell-group application chronology");
		bonus->spellApplicationOrder = value->Integer();
	}

	if(ability.Struct().contains("statusTags"))
	{
		value = &ability["statusTags"];
		if(value->getType() != JsonNode::JsonType::DATA_VECTOR)
			throw std::runtime_error("Bonus statusTags must be an array of known status tag strings");
		for(const JsonNode & tagNode : value->Vector())
		{
			if(tagNode.getType() != JsonNode::JsonType::DATA_STRING)
				throw std::runtime_error("Bonus statusTags entries must be strings");
			if(tagNode.String() != "DEBUFF" && tagNode.String() != "NON_TRANSFERABLE")
				throw std::runtime_error("Unknown bonus status tag: " + tagNode.String());
			const auto tag = tagNode.String() == "DEBUFF" ? BonusStatusTag::DEBUFF : BonusStatusTag::NON_TRANSFERABLE;
			if(std::find(bonus->statusTags.begin(), bonus->statusTags.end(), tag) != bonus->statusTags.end())
				throw std::runtime_error("Duplicate bonus status tag: " + tagNode.String());
			bonus->statusTags.push_back(tag);
		}
	}

	if(ability.Struct().contains("statusIdentity"))
	{
		value = &ability["statusIdentity"];
		if(value->getType() != JsonNode::JsonType::DATA_STRING)
			throw std::runtime_error("Bonus statusIdentity must be a string");
		bonus->statusIdentity = value->String();
	}
	if(!bonus->hasValidStatusMetadata())
		throw std::runtime_error("Invalid bonus status metadata");
	if(ability.Struct().contains("abilityProvenance"))
		bonus->abilityDescriptor = CreatureAbilityDescriptor::fromJson(ability["abilityProvenance"]);
}
