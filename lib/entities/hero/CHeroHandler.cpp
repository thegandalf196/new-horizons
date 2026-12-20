/*
 * CHeroHandler.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CHeroHandler.h"
#include "NewHorizonsDefaultHeroRoster.h"
#include "NewHorizonsBiographyText.h"
#include "NewHorizonsHeroRules.h"

#include "CHero.h"

#include "../../GameLibrary.h"
#include "../../constants/StringConstants.h"
#include "../../CCreatureHandler.h"
#include "../../IGameSettings.h"
#include "../../bonuses/BonusParameters.h"
#include "../../bonuses/Limiters.h"
#include "../../bonuses/Updaters.h"
#include "../../json/JsonBonus.h"
#include "../../json/JsonUtils.h"
#include "../../modding/IdentifierStorage.h"
#include "../../CSkillHandler.h"
#include "../../spells/CSpell.h"
#include "../../texts/CGeneralTextHandler.h"
#include "../../texts/CLegacyConfigParser.h"

namespace
{
std::optional<SpellID> damageSpellSpecialtyTarget(SpellID sourceSpell)
{
	const CSpell * spell = sourceSpell.toSpell();
	if(!spell)
		return std::nullopt;

	// Fire Wall's cast-time bonus is authored on both the visible spell and its
	// hidden trigger. They are one specialty family; the trigger only consumes
	// the already-snapshotted cast value and must not receive a second boost.
	if(spell->getJsonKey() == "core:fireWallTrigger")
		return SpellID(SpellID::FIRE_WALL);
	if(!spell->isDamage())
		return std::nullopt;
	return sourceSpell;
}

std::optional<SpellID> nonDamageSpellSpecialtyTarget(SpellID sourceSpell)
{
	const CSpell * spell = sourceSpell.toSpell();
	if((sourceSpell == SpellID::CURE || sourceSpell == SpellID::RESURRECTION)
		&& spell && !spell->isDamage())
		return sourceSpell;
	return std::nullopt;
}

bool plainDamageSpellSpecialtyBonus(const JsonNode & definition)
{
	if(!definition["valueType"].isString() || definition["valueType"].String() != "BASE_NUMBER")
		return false;
	for(const auto key : {"addInfo", "limiters", "propagator", "updater", "propagationUpdater", "effectRange", "stacking"})
		if(!definition[key].isNull())
			return false;
	return true;
}

bool exactAdelaBlessSpecialtyBonus(const CHero * hero, const std::string & name, const JsonNode & definition)
{
	if(!hero || hero->getJsonKey() != "core:adela" || name != "bless"
		|| !definition.isStruct() || definition.Struct().size() != 4
		|| !definition["type"].isString() || definition["type"].String() != "GENERAL_DAMAGE_PREMY"
		|| !definition["val"].isNumber() || definition["val"].Float() != 3.0
		|| !definition["updater"].isString()
		|| definition["updater"].String() != "TIMES_HERO_LEVEL_DIVIDE_STACK_LEVEL")
		return false;

	const auto & limiters = definition["limiters"];
	if(!limiters.isVector() || limiters.Vector().size() != 1)
		return false;
	const auto & limiter = limiters.Vector().front();
	return limiter.isStruct() && limiter.Struct().size() == 3
		&& limiter["type"].isString() && limiter["type"].String() == "HAS_ANOTHER_BONUS_LIMITER"
		&& limiter["bonusSourceType"].isString() && limiter["bonusSourceType"].String() == "SPELL_EFFECT"
		&& limiter["bonusSourceID"].isString() && limiter["bonusSourceID"].String() == "bless";
}

bool exactNavigationSpecialtyBonus(const CHero * hero, const std::string & name, const JsonNode & definition)
{
	if(!hero || (hero->getJsonKey() != "core:sylvia" && hero->getJsonKey() != "core:voy")
		|| name != "navigationSpecialty" || !definition.isStruct() || definition.Struct().size() != 4
		|| !definition["type"].isString() || definition["type"].String() != "MOVEMENT"
		|| !definition["subtype"].isString() || definition["subtype"].String() != "heroMovementSea")
		return false;
	const auto & updater = definition["updater"];
	const auto & limiter = definition["limiters"];
	return updater.isStruct() && updater.Struct().size() == 3
		&& updater["type"].isString() && updater["type"].String() == "GROWS_WITH_LEVEL"
		&& updater["valPer20"].isNumber() && updater["valPer20"].Float() == 1500
		&& updater["stepSize"].isNumber() && updater["stepSize"].Float() == 1
		&& limiter.isStruct() && limiter.Struct().size() == 3
		&& limiter["type"].isString() && limiter["type"].String() == "HAS_ANOTHER_BONUS_LIMITER"
		&& limiter["bonusSourceType"].isString() && limiter["bonusSourceType"].String() == "SECONDARY_SKILL"
		&& limiter["bonusSourceID"].isString() && limiter["bonusSourceID"].String() == "navigation";
}
}

CHeroHandler::~CHeroHandler() = default;

CHeroHandler::CHeroHandler()
{
	loadExperience();
}

const std::vector<std::string> & CHeroHandler::getTypeNames() const
{
	static const std::vector<std::string> typeNames = { "hero" };
	return typeNames;
}

std::shared_ptr<CHero> CHeroHandler::loadFromJson(const std::string & scope, const JsonNode & node, const std::string & identifier, size_t index)
{
	assert(identifier.find(':') == std::string::npos);
	assert(!scope.empty());

	auto hero = std::make_shared<CHero>();
	hero->ID = HeroTypeID(index);
	hero->identifier = identifier;
	hero->modScope = scope;
	hero->gender = node["female"].Bool() ? EHeroGender::FEMALE : EHeroGender::MALE;
	hero->special = node["special"].Bool();
	//Default - both false
	hero->onlyOnWaterMap = node["onlyOnWaterMap"].Bool();
	hero->onlyOnMapWithoutWater = node["onlyOnMapWithoutWater"].Bool();

	LIBRARY->generaltexth->registerString(scope, hero->getNameTextID(), node["texts"]["name"]);
	LIBRARY->generaltexth->registerString(scope, hero->getBiographyTextID(), node["texts"]["biography"]);
	LIBRARY->generaltexth->registerString(scope, hero->getSpecialtyNameTextID(), node["texts"]["specialty"]["name"]);
	LIBRARY->generaltexth->registerString(scope, hero->getSpecialtyTooltipTextID(), node["texts"]["specialty"]["tooltip"]);
	LIBRARY->generaltexth->registerString(scope, hero->getSpecialtyDescriptionTextID(), node["texts"]["specialty"]["description"]);

	hero->iconSpecSmall = node["images"]["specialtySmall"].String();
	hero->iconSpecLarge = node["images"]["specialtyLarge"].String();
	hero->portraitSmall = node["images"]["small"].String();
	hero->portraitLarge = node["images"]["large"].String();
	hero->battleImage = AnimationPath::fromJson(node["battleImage"]);

	loadHeroArmy(hero.get(), node);
	loadHeroSkills(hero.get(), node);
	loadHeroSpecialty(hero.get(), node);

	LIBRARY->identifiers()->requestIdentifier("heroClass", node["class"],
	[=](si32 classID)
	{
		hero->heroClass = HeroClassID(classID).toHeroClass();
	});

	return hero;
}

void CHeroHandler::loadHeroArmy(CHero * hero, const JsonNode & node) const
{
	assert(node["army"].Vector().size() <= 3); // anything bigger is useless - army initialization uses up to 3 slots

	hero->initialArmy.resize(node["army"].Vector().size());

	for (size_t i=0; i< hero->initialArmy.size(); i++)
	{
		const JsonNode & source = node["army"].Vector()[i];

		hero->initialArmy[i].minAmount = static_cast<ui32>(source["min"].Float());
		hero->initialArmy[i].maxAmount = static_cast<ui32>(source["max"].Float());

		if (hero->initialArmy[i].minAmount > hero->initialArmy[i].maxAmount)
		{
			logMod->error("Hero %s has minimal army size (%d) greater than maximal size (%d)!", hero->getJsonKey(), hero->initialArmy[i].minAmount, hero->initialArmy[i].maxAmount);
			std::swap(hero->initialArmy[i].minAmount, hero->initialArmy[i].maxAmount);
		}

		LIBRARY->identifiers()->requestIdentifier("creature", source["creature"], [=](si32 creature)
		{
			hero->initialArmy[i].creature = CreatureID(creature);
		});
	}
}

void CHeroHandler::loadHeroSkills(CHero * hero, const JsonNode & node) const
{
	for(const JsonNode &set : node["skills"].Vector())
	{
		int skillLevel = static_cast<int>(std::ranges::find(NSecondarySkill::levels, set["level"].String()) - std::begin(NSecondarySkill::levels));
		if (skillLevel < MasteryLevel::LEVELS_SIZE)
		{
			size_t currentIndex = hero->secSkillsInit.size();
			hero->secSkillsInit.emplace_back(SecondarySkill(-1), skillLevel);

			LIBRARY->identifiers()->requestIdentifier("skill", set["skill"], [=](si32 id)
			{
				hero->secSkillsInit[currentIndex].first = SecondarySkill(id);
			});
		}
		else
		{
			logMod->error("Unknown skill level: %s", set["level"].String());
		}
	}

	// spellbook is considered present if hero have "spellbook" entry even when this is an empty set (0 spells)
	hero->haveSpellBook = !node["spellbook"].isNull();

	for(const JsonNode & spell : node["spellbook"].Vector())
	{
		LIBRARY->identifiers()->requestIdentifier("spell", spell,
		[=](si32 spellID)
		{
			hero->spells.insert(SpellID(spellID));
		});
	}

	for(const JsonNode & perk : node["startingPerks"].Vector())
		hero->startingPerks.push_back({perk["skill"].String(), perk["perk"].String()});

	for(const JsonNode & spell : node["excludedSpells"].Vector())
	{
		LIBRARY->identifiers()->requestIdentifier("spell", spell,
		[=](si32 spellID)
		{
			hero->excludedSpells.insert(SpellID(spellID));
		});
	}
}

std::vector<std::shared_ptr<Bonus>> CHeroHandler::createCreatureSpecialty(CreatureID cid, int fixedLevel, int growthPerStep) const
{
	std::vector<std::shared_ptr<Bonus>> result;
	const auto & specCreature = *cid.toCreature();

	if (fixedLevel == 0)
		fixedLevel = specCreature.getLevel();

	if (fixedLevel == 0)
	{
		fixedLevel = 5;
		logMod->warn("Creature '%s' of level 0 has hero with generic specialty! Please specify level explicitly or give creature non-zero level", specCreature.getJsonKey());
	}

	if (growthPerStep == 0)
		growthPerStep = LIBRARY->engineSettings()->getInteger(EGameSettings::HEROES_SPECIALTY_CREATURE_GROWTH);

	{
		auto bonus = std::make_shared<Bonus>();
		bonus->limiter.reset(new CCreatureTypeLimiter(specCreature, true));
		bonus->type = BonusType::STACKS_SPEED;
		bonus->val = 1;
		result.push_back(bonus);
	}

	for (const auto & skill : { PrimarySkill::ATTACK, PrimarySkill::DEFENSE})
	{
		auto bonus = std::make_shared<Bonus>();
		bonus->type = BonusType::PRIMARY_SKILL;
		bonus->subtype = BonusSubtypeID(skill);
		bonus->val = growthPerStep;
		bonus->valType = BonusValueType::PERCENT_TO_TARGET_TYPE;
		bonus->targetSourceType = BonusSource::CREATURE_ABILITY;
		bonus->limiter.reset(new CCreatureTypeLimiter(specCreature, true));
		bonus->updater.reset(new TimesHeroLevelUpdater(fixedLevel));
		result.push_back(bonus);
	}
	return result;
}

std::vector<std::shared_ptr<Bonus>> CHeroHandler::createSecondarySkillSpecialty(SecondarySkill skillID, int growthPerStep) const
{
	std::vector<std::shared_ptr<Bonus>> result;
	const auto & skillPtr = LIBRARY->skillh->objects[skillID.getNum()];

	if (skillPtr->specialtyTargetBonuses.empty())
		logMod->warn("Skill '%s' does not supports generic specialties!", skillPtr->getJsonKey());

	if (growthPerStep == 0)
		growthPerStep = LIBRARY->engineSettings()->getInteger(EGameSettings::HEROES_SPECIALTY_SECONDARY_SKILL_GROWTH);

	for (const auto & bonus : skillPtr->specialtyTargetBonuses)
	{
		auto bonusCopy = std::make_shared<Bonus>(*bonus);
		bonusCopy->val = growthPerStep;
		result.push_back(bonusCopy);
	}

	return result;
}

std::vector<std::shared_ptr<Bonus>> CHeroHandler::createSpellScalingSpecialty(SpellID spellID, int growthPerStep) const
{
	if (growthPerStep == 0)
		growthPerStep = LIBRARY->engineSettings()->getInteger(EGameSettings::HEROES_SPECIALTY_SPELL_SCALING);

	auto bonus = std::make_shared<Bonus>();
	bonus->type = BonusType::SPECIAL_SPELL_SCALING;
	bonus->subtype = BonusSubtypeID(spellID);
	bonus->val = growthPerStep;
	return { bonus };
}

std::vector<std::shared_ptr<Bonus>> CHeroHandler::createSpellFixedSpecialty(SpellID spellID, const std::vector<int32_t> & values) const
{
	auto bonus = std::make_shared<Bonus>();
	bonus->type = BonusType::SPECIAL_PECULIAR_ENCHANT;
	bonus->subtype = BonusSubtypeID(spellID);
	// empty -> legacy per-tier bracket; otherwise explicit per-tier values
	if (!values.empty())
		bonus->parameters = std::make_shared<BonusParameters>(values);
	return { bonus };
}

void CHeroHandler::beforeValidate(JsonNode & object)
{
	//handle "base" specialty info
	JsonNode & specialtyNode = object["specialty"];
	if(specialtyNode.getType() == JsonNode::JsonType::DATA_STRUCT)
	{
		if(specialtyNode.Struct().count("base") != 0)
		{
			const JsonNode & base = specialtyNode["base"];
			if(specialtyNode["bonuses"].isNull())
			{
				logMod->warn("specialty has base without bonuses");
			}
			else
			{
				JsonMap & bonuses = specialtyNode["bonuses"].Struct();
				for(std::pair<std::string, JsonNode> keyValue : bonuses)
					JsonUtils::inherit(bonuses[keyValue.first], base);
			}
			specialtyNode.Struct().erase("base");
		}
	}
}

void CHeroHandler::loadHeroSpecialty(CHero * hero, const JsonNode & node) const
{
	auto prepSpec = [=](std::shared_ptr<Bonus> bonus)
	{
		if(!bonus)
			throw std::runtime_error("Hero specialty contains an invalid bonus");
		bonus->duration = BonusDuration::PERMANENT;
		bonus->source = BonusSource::HERO_SPECIAL;
		bonus->sid = BonusSourceID(hero->getId());
		return bonus;
	};

	//new format, using bonus system
	const JsonNode & specialtyNode = node["specialty"];
	if(specialtyNode.getType() != JsonNode::JsonType::DATA_STRUCT)
	{
		logMod->error("Unsupported speciality format for hero %s!", hero->getNameTranslated());
		return;
	}

	//creature specialty - alias for simplicity
	const JsonNode & creatureLineConversion = specialtyNode["creatureLineConversion"];
	std::set<std::string> creatureLineBonusNames;
	std::vector<std::shared_ptr<Bonus>> creatureLineBonuses;
	if(!creatureLineConversion.isNull())
	{
		if(!specialtyNode["creature"].isNull())
			throw std::runtime_error("Hero specialty cannot combine creature and creatureLineConversion");
		if(!creatureLineConversion.isStruct() || !creatureLineConversion["creature"].isString()
			|| creatureLineConversion["creature"].String().empty()
			|| !creatureLineConversion["bonuses"].isVector() || creatureLineConversion["bonuses"].Vector().empty()
			|| !specialtyNode["bonuses"].isStruct())
			throw std::runtime_error("Hero creatureLineConversion requires a creature and nonempty named bonuses");
		for(const auto & entry : creatureLineConversion.Struct())
			if(entry.first != "creature" && entry.first != "bonuses")
				throw std::runtime_error("Unknown hero creatureLineConversion field");
		for(const auto & name : creatureLineConversion["bonuses"].Vector())
		{
			if(!name.isString() || name.String().empty() || !creatureLineBonusNames.insert(name.String()).second)
				throw std::runtime_error("Hero creatureLineConversion bonus names must be nonempty and unique");
			const auto bonus = specialtyNode["bonuses"].Struct().find(name.String());
			if(bonus == specialtyNode["bonuses"].Struct().end() || !bonus->second.isStruct())
				throw std::runtime_error("Hero creatureLineConversion references a missing specialty bonus");
		}
	}
	if(!specialtyNode["creature"].isNull())
	{
		const JsonNode & creatureNode = specialtyNode["creature"];
		int targetLevel = specialtyNode["creatureLevel"].Integer();
		int stepSize = specialtyNode["stepSize"].Integer();

		LIBRARY->identifiers()->requestIdentifier("creature", creatureNode, [this, hero, prepSpec, targetLevel, stepSize](si32 creature)
		{
			CHero::CreatureLineSpecialtyAlias alias;
			alias.creature = CreatureID(creature);
			for (const auto & bonus : createCreatureSpecialty(alias.creature, targetLevel, stepSize))
			{
				auto prepared = prepSpec(bonus);
				alias.bonuses.push_back(prepared);
				hero->specialty.push_back(std::move(prepared));
			}
			hero->creatureLineSpecialtyAlias = std::move(alias);
		});
	}

	//secondary skill specialty - alias for simplicity
	if(!specialtyNode["secondary"].isNull())
	{
		const JsonNode & skillNode = specialtyNode["secondary"];
		int stepSize = specialtyNode["stepSize"].Integer();

		LIBRARY->identifiers()->requestIdentifier("secondarySkill", skillNode, [this, hero, stepSize](si32 skill)
		{
			const SecondarySkill specialtySkill(skill);
			hero->secondarySkillSpecialtyAlias = CHero::SecondarySkillSpecialtyAlias{specialtySkill, {}};
			skillSpecialtiesToGenerate.push_back({hero->ID, specialtySkill, stepSize});
		});
	}

	//damage/heal spell specialty - alias for simplicity
	if(!specialtyNode["spellScalingPercentage"].isNull())
	{
		const JsonNode & spellNode = specialtyNode["spellScalingPercentage"];
		int val = specialtyNode["spellScalingVal"].Integer();

		LIBRARY->identifiers()->requestIdentifier("spell", spellNode, [this, hero, prepSpec, val](si32 spell)
		{
			for (const auto & bonus : createSpellScalingSpecialty(SpellID(spell), val))
			{
				auto prepared = prepSpec(bonus);
				hero->specialty.push_back(prepared);
				if(val == 0 && hero->getJsonKey() == "core:astral" && spell == SpellID::HYPNOTIZE)
					hero->spellSpecialtySuccessorProducers.push_back({SpellID(spell), "new-horizons:phantomArmy", false, prepared});
				if(val == 0 && hero->getJsonKey() == "core:septienna" && spell == SpellID::DEATH_RIPPLE)
					hero->spellSpecialtySuccessorProducers.push_back({SpellID(spell), "new-horizons:plague", true, prepared});
				if(const auto family = damageSpellSpecialtyTarget(SpellID(spell)))
					hero->damageSpellSpecialtyProducers.push_back({*family, prepared, true});
				if(const auto family = nonDamageSpellSpecialtyTarget(SpellID(spell)))
					hero->nonDamageSpellSpecialtyProducers.push_back({*family, prepared, true});
				else if(hero->getJsonKey() == "core:thant" && spell == SpellID::ANIMATE_DEAD)
					hero->nonDamageSpellSpecialtyProducers.push_back({SpellID(spell), prepared, true});
			}
		});
	}

	//fixed buff/debuff spell specialty - alias for simplicity
	if(!specialtyNode["spellFixedAdditive"].isNull())
	{
		const JsonNode & spellNode = specialtyNode["spellFixedAdditive"];
		std::vector<int32_t> values;
		for(const auto & entry : specialtyNode["spellFixedValues"].Vector())
			values.push_back(static_cast<int32_t>(entry.Integer()));

		LIBRARY->identifiers()->requestIdentifier("spell", spellNode, [this, hero, prepSpec, values](si32 spell)
		{
			for (const auto & bonus : createSpellFixedSpecialty(SpellID(spell), values))
			{
				auto prepared = prepSpec(bonus);
				hero->specialty.push_back(prepared);
				if(values.empty() && hero->getJsonKey() == "core:ash" && spell == SpellID::BLOODLUST)
					hero->spellSpecialtySuccessorProducers.push_back({SpellID(spell), "core:fireball", true, prepared});
				if(values.empty() && hero->getJsonKey() == "core:darkstorn" && spell == SpellID::STONE_SKIN)
					hero->spellSpecialtySuccessorProducers.push_back({SpellID(spell), "new-horizons:hexOfPain", true, prepared});
				if(spell == SpellID::HASTE && values.empty()
					&& (hero->getJsonKey() == "core:cyra" || hero->getJsonKey() == "core:brissa"
						|| hero->getJsonKey() == "core:terek"))
					hero->nonDamageSpellSpecialtyProducers.push_back({SpellID(spell), prepared, true});
				else if(hero->getJsonKey() == "core:coronius" && spell == SpellID::SLAYER
					&& values == std::vector<int32_t>{4, 3, 2, 1, 0, 0, 0})
					hero->damageSpellSpecialtyProducers.push_back({SpellID(spell), prepared, true});
				else if(values.empty()
					&& ((spell == SpellID::WEAKNESS && (hero->getJsonKey() == "core:cuthbert"
						|| hero->getJsonKey() == "core:olema" || hero->getJsonKey() == "core:mirlanda"))
						|| (spell == SpellID::STONE_SKIN && hero->getJsonKey() == "core:xsi")))
					hero->nonDamageSpellSpecialtyProducers.push_back({SpellID(spell), prepared, true});
				else if(hero->getJsonKey() == "core:aenain" && spell == SpellID::DISRUPTING_RAY
					&& values == std::vector<int32_t>{-2})
					hero->nonDamageSpellSpecialtyProducers.push_back({SpellID(spell), prepared, true});
				else if(spell == SpellID::STONE_SKIN && values.empty()
					&& (hero->getJsonKey() == "core:merist" || hero->getJsonKey() == "core:labetha"))
					hero->nonDamageSpellSpecialtyProducers.push_back({SpellID(spell), prepared, true});
				else if(values.empty() && ((spell == SpellID::PRAYER && hero->getJsonKey() == "core:loynis")
					|| (spell == SpellID::BLOODLUST && hero->getJsonKey() == "core:inteus")))
					hero->nonDamageSpellSpecialtyProducers.push_back({SpellID(spell), prepared, true});
			}
		});
	}

	for(const auto & keyValue : specialtyNode["bonuses"].Struct())
	{
		// A mod patch uses null to erase an inherited named specialty bonus.
		// The merge keeps the key so downstream patches can still address it;
		// it is not a bonus definition and must never be sent to parseBonus().
		if(!keyValue.second.isNull())
		{
			auto prepared = prepSpec(JsonUtils::parseBonus(keyValue.second));
			hero->specialty.push_back(prepared);
			if(creatureLineBonusNames.contains(keyValue.first))
				creatureLineBonuses.push_back(prepared);
			const auto & definition = keyValue.second;
			if(keyValue.first == "fortune" && definition.isStruct() && definition.Struct().size() == 3
				&& definition["type"].isString() && definition["type"].String() == "SPECIAL_FIXED_VALUE_ENCHANT"
				&& definition["subtype"].isString() && definition["subtype"].String() == "fortune"
				&& definition["addInfo"].isNumber() && definition["addInfo"].Float() == 3
				&& (hero->getJsonKey() == "core:melodia" || hero->getJsonKey() == "core:daremyth"))
				hero->spellSpecialtySuccessorProducers.push_back({SpellID(SpellID::FORTUNE),
					hero->getJsonKey() == "core:melodia" ? "core:bless" : "core:haste", false, prepared});
			if(exactAdelaBlessSpecialtyBonus(hero, keyValue.first, keyValue.second))
				hero->nonDamageSpellSpecialtyProducers.push_back({SpellID(SpellID::BLESS), prepared, true});
			if(exactNavigationSpecialtyBonus(hero, keyValue.first, keyValue.second))
				hero->navigationSpecialtyProducer = prepared;

			const JsonNode subtype = keyValue.second["subtype"];
			if(!subtype.isString())
				continue;
			const bool supported = plainDamageSpellSpecialtyBonus(keyValue.second);
			const JsonNode bonusType = keyValue.second["type"];
			LIBRARY->identifiers()->requestIdentifier("bonus", bonusType,
				[hero, prepared, subtype, supported](si32 id)
				{
					if(static_cast<BonusType>(id) != BonusType::SPECIFIC_SPELL_DAMAGE)
						return;
					LIBRARY->identifiers()->requestIdentifier("spell", subtype,
						[hero, prepared, supported](si32 spell)
						{
							if(const auto family = damageSpellSpecialtyTarget(SpellID(spell)))
								hero->damageSpellSpecialtyProducers.push_back({*family, prepared, supported});
						});
				});
		}
	}
	if(!creatureLineConversion.isNull())
	{
		if(creatureLineBonuses.size() != creatureLineBonusNames.size())
			throw std::runtime_error("Hero creatureLineConversion did not resolve its complete bonus package");
		// Mark the exact original package, without generating alias bonuses or
		// changing legacy instances. Saved-rule conversion owns its replacement.
		LIBRARY->identifiers()->requestIdentifier("creature", creatureLineConversion["creature"],
			[hero, creatureLineBonuses](si32 creature)
			{
				hero->creatureLineSpecialtyAlias = CHero::CreatureLineSpecialtyAlias{CreatureID(creature), creatureLineBonuses};
			});
	}
}

void CHeroHandler::loadExperience()
{
	expPerLevel.push_back(0);
	expPerLevel.push_back(1000);
	expPerLevel.push_back(2000);
	expPerLevel.push_back(3200);
	expPerLevel.push_back(4600);
	expPerLevel.push_back(6200);
	expPerLevel.push_back(8000);
	expPerLevel.push_back(10000);
	expPerLevel.push_back(12200);
	expPerLevel.push_back(14700);
	expPerLevel.push_back(17500);
	expPerLevel.push_back(20600);
	expPerLevel.push_back(24320);
	expPerLevel.push_back(28784);
	expPerLevel.push_back(34140);

	for (;;)
	{
		auto i = expPerLevel.size() - 1;
		auto currExp = expPerLevel[i];
		auto prevExp = expPerLevel[i-1];
		auto prevDiff = currExp - prevExp;
		auto nextDiff = prevDiff + prevDiff / 5;
		auto maxExp = std::numeric_limits<decltype(currExp)>::max();

		if (currExp > maxExp - nextDiff)
			break; // overflow point reached

		expPerLevel.push_back (currExp + nextDiff);
	}
}

/// convert h3-style ID (e.g. Gobin Wolf Rider) to vcmi (e.g. goblinWolfRider)
static std::string genRefName(std::string input)
{
	boost::algorithm::replace_all(input, " ", ""); //remove spaces
	input[0] = std::tolower(input[0]); // to camelCase
	return input;
}

std::vector<JsonNode> CHeroHandler::loadLegacyData()
{
	size_t dataSize = LIBRARY->engineSettings()->getInteger(EGameSettings::TEXTS_HERO);

	objects.resize(dataSize);
	std::vector<JsonNode> h3Data;
	h3Data.reserve(dataSize);

	CLegacyConfigParser specParser(TextPath::builtin("DATA/HEROSPEC.TXT"));
	CLegacyConfigParser bioParser(TextPath::builtin("DATA/HEROBIOS.TXT"));
	CLegacyConfigParser parser(TextPath::builtin("DATA/HOTRAITS.TXT"));

	parser.endLine(); //ignore header
	parser.endLine();

	specParser.endLine(); //ignore header
	specParser.endLine();
	const bool revisedBiographies = newHorizonsHeroes::usesRules(
		LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS));
	const std::string biographyLanguage = CGeneralTextHandler::getInstalledLanguage();

	for (int i=0; i<GameConstants::HEROES_QUANTITY; i++)
	{
		JsonNode heroData;

		heroData["texts"]["name"].String() = parser.readString();
		heroData["texts"]["biography"].String() = newHorizonsHeroes::inheritedBiographyText(
			bioParser.readString(), revisedBiographies, biographyLanguage);
		heroData["texts"]["specialty"]["name"].String() = specParser.readString();
		heroData["texts"]["specialty"]["tooltip"].String() = specParser.readString();
		heroData["texts"]["specialty"]["description"].String() = specParser.readString();

		for(int x=0;x<3;x++)
		{
			JsonNode armySlot;
			armySlot["min"].Float() = parser.readNumber();
			armySlot["max"].Float() = parser.readNumber();
			armySlot["creature"].String() = genRefName(parser.readString());

			heroData["army"].Vector().push_back(armySlot);
		}
		parser.endLine();
		specParser.endLine();
		bioParser.endLine();

		h3Data.push_back(heroData);
	}
	return h3Data;
}

void CHeroHandler::loadObject(const std::string & scope, const std::string & name, const JsonNode & data)
{
	size_t index = objects.size();
	static const int specialFramesCount = 2; // reserved for 2 special frames
	auto object = loadFromJson(scope, data, name, index);
	object->imageIndex = static_cast<si32>(index) + specialFramesCount;

	objects.emplace_back(object);

	registerObject(scope, "hero", name, data, object->getIndex());
}

void CHeroHandler::loadObject(const std::string & scope, const std::string & name, const JsonNode & data, size_t index)
{
	auto object = loadFromJson(scope, data, name, index);
	object->imageIndex = static_cast<si32>(index);

	assert(objects[index] == nullptr); // ensure that this id was not loaded before
	objects[index] = object;

	registerObject(scope, "hero", name, data, object->getIndex());
}

ui32 CHeroHandler::level (TExpType experience) const
{
	return static_cast<ui32>(std::ranges::upper_bound(expPerLevel, experience) - std::begin(expPerLevel));
}

TExpType CHeroHandler::reqExp (ui32 level) const
{
	if(!level)
		return 0;

	if (level <= expPerLevel.size())
	{
		return expPerLevel[level-1];
	}
	else
	{
		logGlobal->warn("A hero has reached unsupported amount of experience");
		return expPerLevel[expPerLevel.size()-1];
	}
}

ui32 CHeroHandler::maxSupportedLevel() const
{
	return expPerLevel.size();
}

const std::set<HeroTypeID> & CHeroHandler::getDefaultAllowed() const
{
	return defaultAllowed;
}

void CHeroHandler::afterLoadFinalization()
{
	for(const auto & hero : objects)
		if (hero && !hero->special)
			defaultAllowed.insert(hero->getId());
	newHorizonsHeroes::applyDefaultHeroRosterReplacements(defaultAllowed,
		LIBRARY->engineSettings()->getValue(EGameSettings::HEROES_NEW_HORIZONS));

	auto prepSpec = [](HeroTypeID hero, std::shared_ptr<Bonus> bonus)
	{
		bonus->duration = BonusDuration::PERMANENT;
		bonus->source = BonusSource::HERO_SPECIAL;
		bonus->sid = BonusSourceID(hero);
		return bonus;
	};

	// Workaround for loading order issue
	// To load secondary skill specialty, bonus ID's must be loaded first
	// However, identifier request only guarantee that requested object itself is loaded
	// Meaning, it is possible for skill ID to be resolved before bonus ID is resolved,
	// leading to createSecondarySkillSpecialty creating copy of incomplete bonus
	for (const auto & specialty : skillSpecialtiesToGenerate)
	{
		auto & hero = objects.at(specialty.hero.getNum());
		for (const auto & bonus : createSecondarySkillSpecialty(specialty.skill, specialty.stepSize))
		{
			auto prepared = prepSpec(specialty.hero, bonus);
			hero->specialty.push_back(prepared);
			if(hero->secondarySkillSpecialtyAlias
				&& hero->secondarySkillSpecialtyAlias->skill == specialty.skill)
				hero->secondarySkillSpecialtyAlias->bonuses.push_back(std::move(prepared));
		}
	}
}
