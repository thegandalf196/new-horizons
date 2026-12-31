/*
 * CBonusTypeHandler.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#define INSTANTIATE_CBonusTypeHandler_HERE

#include "CBonusTypeHandler.h"
#include "battle/BattleReach.h"
#include "battle/BattleInfo.h"
#include "battle/CreatureAbilityChance.h"
#include "CStack.h"
#include "entities/hero/NewHorizonsFortressSpecialties.h"

#include "filesystem/Filesystem.h"

#include "CCreatureHandler.h"
#include <vcmi/Creature.h>
#include <vcmi/spells/Spell.h>
#include "bonuses/BonusParameters.h"
#include "scripting/ScriptService.h"
#include "GameConstants.h"
#include "GameLibrary.h"
#include "modding/ModScope.h"
#include "modding/IdentifierStorage.h"
#include "texts/CGeneralTextHandler.h"
#include "texts/PercentageFormatting.h"
#include "json/JsonUtils.h"
#include "spells/CSpellHandler.h"
#include "spells/CreatureSpellElements.h"

///CBonusType

std::string CBonusType::getDescriptionTextID() const
{
	return TextIdentifier( "core", "bonus", identifier, "description").get();
}

///CBonusTypeHandler

CBonusTypeHandler::CBonusTypeHandler()
{
	//register predefined bonus types

	// MOD COMPATIBILITY FOR 1.6
	registerObject(ModScope::scopeBuiltin(), "bonus", "FEAR", JsonNode(), 0);
	registerObject(ModScope::scopeBuiltin(), "bonus", "FEARLESS", JsonNode(), 0);

#define BONUS_NAME(x) { #x },
	builtinBonusNames = {
		BONUS_LIST
	};
#undef BONUS_NAME

	for (int i = 0; i < builtinBonusNames.size(); ++i)
	{
		auto type = std::make_shared<CBonusType>();
		type->identifier = builtinBonusNames[i]; // Identity exists even without optional display metadata.
		bonusTypes.push_back(std::move(type));
	}

	for (int i = 0; i < builtinBonusNames.size(); ++i)
		registerObject(ModScope::scopeBuiltin(), "bonus", builtinBonusNames[i], JsonNode(), i);
}

CBonusTypeHandler::~CBonusTypeHandler() = default;

std::string CBonusTypeHandler::bonusToString(const std::shared_ptr<Bonus> & bonus, const IBonusBearer * bearer) const
{
	if(!bearer)
		throw std::runtime_error("CBonusTypeHandler::bonusToString: invalid bonus system node!"); 

	// It reaches the whole army and matters only to creatures that cast such a spell.
	if(bonus->type == BonusType::ELEMENTAL_SPELL_DAMAGE
		&& !spells::castsDamageOfElement(*bearer, static_cast<SpellDamageElement>(bonus->subtype.getNum())))
		return "";

	if(bonus->type == BonusType::COMBAT_EVENT_TRIGGER)
		if(const auto * stack = dynamic_cast<const CStack *>(bearer); stack && stack->getBattle()
			&& bonus->subtype == BonusSubtypeID(ScriptID(ScriptID::decode("core:deathStare")))
			&& (!bonus->parameters || bonus->parameters->toCustom<JsonNode>()["situation"].String() != "commander"))
		{
			const int chance = newHorizonsHeroes::deathStareChanceBasisPoints(*stack,
				stack->getBattle()->battleGetOwnerHero(stack), bonus->val);
			auto magnitude = TextOperations::formatBasisPoints(chance);
			magnitude.pop_back(); // Script translations already supply the percent sign.
			return combatScriptToString(bonus, magnitude);
		}

	if(creatureAbilityChance::isChance(*bonus))
	{
		const int chance = bearer->valOfBonuses(bonus->type, bonus->subtype);
		return bonusToString(bonus, chance, creatureAbilityChance::amountText(*bearer, chance));
	}

	const int amount = bonus->type == BonusType::LONG_REACH
		? bearer->valOfBonuses(BonusType::LONG_REACH) : bearer->valOfBonuses(bonus->type, bonus->subtype);
	return bonusToString(bonus, amount, std::to_string(amount));
}

std::string CBonusTypeHandler::bonusToString(const std::shared_ptr<Bonus> & bonus) const
{
	return bonusToString(bonus, bonus->val, std::to_string(bonus->val));
}

/// A json key on its own can name a creature and a spell at once, and an ordinary string parameter
/// must not be mistaken for either, so what a parameter denotes is taken from its schema rather
/// than guessed by asking every service in turn.
std::string CBonusTypeHandler::describeParameter(const JsonNode & value, const std::string & entityType) const
{
	if(entityType == "creature")
		if(const auto * creature = LIBRARY->creatures()->getByName(value.String()))
			return creature->getNamePluralTranslated();

	if(entityType == "spell")
		if(const auto * spell = LIBRARY->spells()->getByName(value.String()))
			return spell->getNameTranslated();

	return value.toCompactString();
}

std::string CBonusTypeHandler::combatScriptToString(const std::shared_ptr<Bonus> & bonus, const std::string & magnitude) const
{
	ScriptID scriptID = bonus->subtype.as<ScriptID>();

	// content declaring a script that does not exist - reported on load, and there is nothing to describe
	if(!scriptID.hasValue())
		return "";

	const ScriptTypeDescription & script = LIBRARY->scriptTypes()->getById(scriptID);

	// only a combat event script is required to describe itself, and only one of those belongs here
	if(script.descriptionTextID.empty())
		return "";

	std::string text = LIBRARY->generaltexth->translate(script.descriptionTextID);

	boost::algorithm::replace_all(text, "${val}", magnitude);

	// besides the magnitude, script parameters are named, so the description refers to them by name
	if(bonus->parameters)
	{
		const JsonNode & properties = script.parametersSchema["properties"];

		for(const auto & parameter : bonus->parameters->toCustom<JsonNode>().Struct())
		{
			const std::string & entityType = properties[parameter.first]["entity"].String();

			boost::algorithm::replace_all(text, "${" + parameter.first + "}", describeParameter(parameter.second, entityType));
		}
	}

	return text;
}

std::string CBonusTypeHandler::bonusToString(const std::shared_ptr<Bonus> & bonus, int bonusValue, const std::string & magnitude) const
{
	// a scripted ability is described by its script - the bonus type is shared by all of them,
	// so the type-level description and its hidden flag can not say anything useful here
	if(bonus->type == BonusType::COMBAT_EVENT_TRIGGER)
		return combatScriptToString(bonus, magnitude);

	const CBonusType & bt = *bonusTypes.at(vstd::to_underlying(bonus->type));
	if(bt.hidden)
		return "";

	std::string textID = bt.getDescriptionTextID();
	std::string text = LIBRARY->generaltexth->translate(textID);

	auto subtype = bonus->subtype.getNum();
	if (bt.subtypeDescriptions.count(subtype))
	{
		std::string fullTextID = textID + '.' + bt.subtypeDescriptions.at(subtype);
		text = LIBRARY->generaltexth->translate(fullTextID);
	}
	else if (bt.valueDescriptions.count(bonusValue))
	{
		std::string fullTextID = textID + '.' + bt.valueDescriptions.at(bonusValue);
		text = LIBRARY->generaltexth->translate(fullTextID);
	}

	// "+25%" or "-5%": a template that wrote the sign itself would print "+-5%".
	if(text.find("${val.signedBasisPoints}") != std::string::npos)
		boost::algorithm::replace_all(text, "${val.signedBasisPoints}", (bonusValue < 0 ? "-" : "+") + TextOperations::formatBasisPoints(std::abs(int64_t{bonusValue})));
	if(text.find("${val.basisPoints}") != std::string::npos)
		boost::algorithm::replace_all(text, "${val.basisPoints}", TextOperations::formatBasisPoints(bonusValue));
	if(bonus->type == BonusType::LONG_REACH && text.find("${reach}") != std::string::npos)
		boost::algorithm::replace_all(text, "${reach}", std::to_string(battleReach::maximumMeleeDistance(bonusValue)));

	if (text.find("${val}") != std::string::npos)
		boost::algorithm::replace_all(text, "${val}", magnitude);

	if (text.find("${subtype.creature}") != std::string::npos && bonus->subtype.as<CreatureID>().hasValue())
		boost::algorithm::replace_all(text, "${subtype.creature}", bonus->subtype.as<CreatureID>().toCreature()->getNamePluralTranslated());

	if (text.find("${subtype.spell}") != std::string::npos && bonus->subtype.as<SpellID>().hasValue())
		boost::algorithm::replace_all(text, "${subtype.spell}", bonus->subtype.as<SpellID>().toSpell()->getNameTranslated());

	return text;
}

std::string CBonusTypeHandler::itemEffectToString(const Bonus & bonus) const
{
	const CBonusType & bt = *bonusTypes.at(vstd::to_underlying(bonus.type));
	const auto subtype = bt.itemEffectSubtypes.find(bonus.subtype.getNum());
	std::string textID = subtype == bt.itemEffectSubtypes.end() ? bt.itemEffect : subtype->second;
	if(bonus.valType == BonusValueType::INDEPENDENT_MIN && !bt.itemEffectLimit.empty())
		textID = bt.itemEffectLimit;
	if(textID.empty())
		return {};

	std::string text = LIBRARY->generaltexth->translate(textID);
	const std::string sign = bonus.val < 0 ? "-" : "+";
	const bool percent = bonus.valType == BonusValueType::PERCENT_TO_BASE || bonus.valType == BonusValueType::PERCENT_TO_ALL;
	boost::algorithm::replace_all(text, "${val.signedBasisPoints}", sign + TextOperations::formatBasisPoints(std::abs(int64_t{bonus.val})));
	boost::algorithm::replace_all(text, "${val.signed}", sign + std::to_string(std::abs(int64_t{bonus.val})) + (percent ? "%" : ""));
	boost::algorithm::replace_all(text, "${val}", std::to_string(bonus.val));
	if(text.find("${subtype.spell}") != std::string::npos && bonus.subtype.as<SpellID>().hasValue())
		boost::algorithm::replace_all(text, "${subtype.spell}", bonus.subtype.as<SpellID>().toSpell()->getNameTranslated());
	return text;
}

ImagePath CBonusTypeHandler::bonusToGraphics(const std::shared_ptr<Bonus> & bonus) const
{
	if(!bonus->customIconPath.empty())
		return bonus->customIconPath;
	const CBonusType & bt = *bonusTypes.at(vstd::to_underlying(bonus->type));

	if (bonus->type == BonusType::SPELL_IMMUNITY && bonus->subtype.as<SpellID>().hasValue())
		return bonus->subtype.as<SpellID>().toSpell()->getIconImmune();

	if (bt.subtypeIcons.count(bonus->subtype.getNum()))
		return bt.subtypeIcons.at(bonus->subtype.getNum());
	if (bt.valueIcons.count(bonus->val))
		return bt.valueIcons.at(bonus->val);
	if(!bt.icon.empty())
		return bt.icon;

	// Only a spell-typed subtype can select a spell's own artwork. Explicit
	// instance and type metadata above remain authoritative for mod authors.
	switch(bonus->type)
	{
	case BonusType::SPELLCASTER:
	case BonusType::SPELL_AFTER_ATTACK:
	case BonusType::SPELL_BEFORE_ATTACK:
	case BonusType::SPELL_LIKE_ATTACK:
	case BonusType::ENCHANTER:
		if(const auto spell = bonus->subtype.as<SpellID>(); spell.hasValue())
		{
			const auto * definition = spell.toSpell();
			if(!definition->getIconBook().empty())
				return ImagePath::builtin(definition->getIconBook());
			if(!definition->getIconEffect().empty())
				return ImagePath::builtin(definition->getIconEffect());
			// Ability cards have a 50x50 icon slot. The original 48x36 status
			// sheet fits it and covers every book spell plus the native creature
			// effects from Stone Gaze to Thunderbolt; 78x65 book frames overflow.
			if(spell <= SpellID::THUNDERBOLT)
				return ImagePath::builtin("SPELLINT.DEF:0:" + std::to_string(spell.getNum() + 1));
		}
		break;
	case BonusType::HATE:
	case BonusType::SKELETON_TRANSFORMER_TARGET:
		if(const auto creature = bonus->subtype.as<CreatureID>(); creature.hasValue())
			return ImagePath::builtin("CPRSMALL.DEF:0:" + std::to_string(creature.toCreature()->getIconIndex()));
		break;
	default:
		break;
	}
	return {};
}

std::vector<JsonNode> CBonusTypeHandler::loadLegacyData()
{
	return {};
}

void CBonusTypeHandler::loadObject(const std::string & scope, const std::string & name, const JsonNode & data)
{
	if (vstd::contains(builtinBonusNames, name))
	{
		//h3 bonus
		BonusType bonus = static_cast<BonusType>(vstd::find_pos(builtinBonusNames, name));
		CBonusType & bt =*bonusTypes.at(vstd::to_underlying(bonus));
		loadItem(data, bt, name);
		logBonus->trace("Loaded bonus type %s", name);
	}
	else
	{
		// new bonus
		registerObject(scope, "bonus", name, data, bonusTypes.size());
		bonusTypes.push_back(std::make_shared<CBonusType>());
		loadItem(data, *bonusTypes.back(), name);
		logBonus->trace("New bonus type %s", name);
	}
}

void CBonusTypeHandler::loadObject(const std::string & scope, const std::string & name, const JsonNode & data, size_t index)
{
	assert(0);
}

void CBonusTypeHandler::loadItem(const JsonNode & source, CBonusType & dest, const std::string & name) const
{
	dest.identifier = name;
	dest.hidden = source["hidden"].Bool(); //Null -> false
	dest.creatureNature = source["creatureNature"].Bool(); //Null -> false
	dest.blockDescriptionPropagation = source["blockDescriptionPropagation"].Bool(); //Null -> false

	if (!dest.hidden)
		LIBRARY->generaltexth->registerString( "vcmi", dest.getDescriptionTextID(), source["description"]);

	loadItemEffect(source["itemEffect"], dest);

	const JsonNode & graphics = source["graphics"];

	if(!graphics.isNull())
		dest.icon = ImagePath::fromJson(graphics["icon"]);

	for (const auto & additionalIcon : graphics["subtypeIcons"].Struct())
	{
		auto path = ImagePath::fromJson(additionalIcon.second);
		LIBRARY->identifiers()->requestIdentifier(additionalIcon.second.getModScope(), additionalIcon.first, [&dest, path](int32_t index)
		{
			dest.subtypeIcons[index] = path;
		});
	}

	for (const auto & additionalIcon : graphics["valueIcons"].Struct())
	{
		auto path = ImagePath::fromJson(additionalIcon.second);
		int value = std::stoi(additionalIcon.first);
		dest.valueIcons[value] = path;
	}

	for (const auto & additionalDescription : source["subtypeDescriptions"].Struct())
	{
		LIBRARY->generaltexth->registerString( "vcmi", dest.getDescriptionTextID() + "." + additionalDescription.first, additionalDescription.second);
		auto stringID = additionalDescription.first;
		LIBRARY->identifiers()->requestIdentifier(additionalDescription.second.getModScope(), additionalDescription.first, [&dest, stringID](int32_t index)
		{
			dest.subtypeDescriptions[index] = stringID;
		});
	}

	for (const auto & additionalDescription : source["valueDescriptions"].Struct())
	{
		LIBRARY->generaltexth->registerString( "vcmi", dest.getDescriptionTextID() + "." + additionalDescription.first, additionalDescription.second);
		auto stringID = additionalDescription.first;
		int value = std::stoi(additionalDescription.first);
		dest.valueDescriptions[value] = stringID;
	}
}

void CBonusTypeHandler::loadItemEffect(const JsonNode & source, CBonusType & dest) const
{
	const auto baseID = TextIdentifier("core", "bonus", dest.identifier, "itemEffect").get();
	const auto registerText = [&](const std::string & textID, const JsonNode & text)
	{
		if(text.isNull())
			return std::string();
		LIBRARY->generaltexth->registerString("vcmi", textID, text);
		return textID;
	};
	dest.itemEffect = registerText(baseID, source["text"]);
	dest.itemEffectLimit = registerText(baseID + ".limit", source["limit"]);
	for(const auto & subtype : source["subtypes"].Struct())
	{
		const auto textID = registerText(baseID + "." + subtype.first, subtype.second);
		LIBRARY->identifiers()->requestIdentifier(subtype.second.getModScope(), subtype.first, [&dest, textID](int32_t index)
		{
			dest.itemEffectSubtypes[index] = textID;
		});
	}
}

const std::string & CBonusTypeHandler::bonusToString(BonusType bonus) const
{
	return bonusTypes.at(static_cast<int>(bonus))->identifier;
}

bool CBonusTypeHandler::isCreatureNatureBonus(BonusType bonus) const
{
	return bonusTypes.at(static_cast<int>(bonus))->creatureNature;
}

bool CBonusTypeHandler::shouldPropagateDescription(BonusType bonus) const
{
	return !bonusTypes.at(static_cast<int>(bonus))->blockDescriptionPropagation;
}


std::vector<BonusType> CBonusTypeHandler::getAllObjets() const
{
	std::vector<BonusType> ret;
	for (int i = 0; i < bonusTypes.size(); ++i)
		ret.push_back(static_cast<BonusType>(i));

	return ret;
}
