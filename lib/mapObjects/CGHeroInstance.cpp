/*
 * CGHeroInstance.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "../entities/hero/ItemLimits.h"
#include "../entities/hero/HeroAttributeScale.h"
#include "../entities/hero/FightingTroops.h"
#include "../entities/hero/HardLeadershipAdmission.h"
#include "../entities/hero/NewHorizonsQuartermaster.h"
#include "GovernorFactionPrograms.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../entities/hero/NewHorizonsFortressAdventureSpecialties.h"
#include "../battle/NewHorizonsSylvanTactics.h"
#include "../entities/hero/NewHorizonsGenieSage.h"
#include "../entities/hero/NewHorizonsPetrifyingBlood.h"
#include "../entities/hero/NewHorizonsDreadCavalry.h"
#include "../entities/hero/NewHorizonsChosenSpecialties.h"
#include "../entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../battle/NewHorizonsConfluxCombatSpecialties.h"
#include "../entities/hero/NewHorizonsCastleSpecialties.h"
#include "../entities/hero/NewHorizonsRampartSpecialties.h"
#include "../entities/hero/NewHorizonsAcademySpecialties.h"
#include "../entities/hero/NewHorizonsPariahLearning.h"
#include "../entities/hero/NewHorizonsCastleAdventureSpecialties.h"
#include "../pathfinder/NewHorizonsProtectedMobility.h"
#include "../pathfinder/NewHorizonsMovement.h"
#include "../battle/HeroCommand.h"
#include "../battle/HeroCommandRules.h"
#include "CGHeroInstance.h"
#include "TravelItems.h"
#include "../entities/hero/NewHorizonsHoardedPower.h"
#include "../entities/hero/NewHorizonsGhostSpecialty.h"
#include "../entities/hero/NewHorizonsLivingInferno.h"
#include "../entities/hero/NewHorizonsAerialSupremacy.h"
#include "../entities/hero/NewHorizonsLearningSpecialties.h"
#include "../entities/hero/HeroStartingProjection.h"
#include "../entities/hero/NecromancyItems.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../entities/hero/NewHorizonsSkillSpecialtyMarker.h"
#include "../entities/hero/NewHorizonsLeadership.h"
#include "../entities/hero/NewHorizonsDiplomacy.h"
#include "NewHorizonsGlyphsOfFear.h"

#include <vcmi/ServerCallback.h>
#include <vcmi/spells/Spell.h>
#include <vstd/RNG.h>

#include <string_view>

#include "../CPlayerState.h"
#include "../callback/IGameInfoCallback.h"
#include "../callback/IGameEventCallback.h"
#include "../callback/IGameRandomizer.h"
#include "../callback/EditorCallback.h"
#include "../texts/CGeneralTextHandler.h"
#include "../texts/MetaString.h"
#include "../TerrainHandler.h"
#include "../RoadHandler.h"
#include "../IGameSettings.h"
#include "../CSoundBase.h"
#include "../CSkillHandler.h"
#include "../battle/NewHorizonsDiscipline.h"
#include "../gameState/CGameState.h"
#include "../gameState/UpgradeInfo.h"
#include "../CCreatureHandler.h"
#include "../bonuses/BonusCustomTypes.h"
#include "../bonuses/Limiters.h"
#include "../bonuses/Updaters.h"
#include "../mapping/CMap.h"
#include "../StartInfo.h"
#include "../GameSettings.h"
#include "CGTownInstance.h"
#include "../entities/artifact/ArtifactUtils.h"
#include "../entities/artifact/CArtifact.h"
#include "../entities/faction/CTownHandler.h"
#include "../entities/hero/CHeroHandler.h"
#include "../entities/hero/CHeroClass.h"
#include "../entities/hero/NewHorizonsNecromancy.h"
#include "../entities/ResourceTypeHandler.h"
#include "../battle/CBattleInfoEssentials.h"
#include "../bonuses/BonusParameters.h"
#include "../campaign/CampaignState.h"
#include "../json/JsonBonus.h"
#include "../pathfinder/TurnInfo.h"
#include "../serializer/JsonSerializeFormat.h"
#include "../spells/CSpell.h"
#include "../spells/CSpellHandler.h"
#include "../spells/ItemGrimoire.h"
#include "../spells/ItemSpellRules.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/NewHorizonsSpellAvailability.h"
#include "../entities/hero/NewHorizonsMasteryEffects.h"
#include "../battle/BattleInfo.h"
#include "../mapObjectConstructors/AObjectTypeHandler.h"
#include "../mapObjectConstructors/CObjectClassesHandler.h"
#include "MiscObjects.h"
#include "../modding/ModScope.h"
#include "../networkPacks/PacksForClient.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "../constants/StringConstants.h"
#include "../battle/Unit.h"
#include "../entities/hero/LeadershipModeContent.h"
#include "CConfigHandler.h"

namespace
{
constexpr int32_t bootsOfLevitationWaterWalkCost = 10;
constexpr int32_t angelWingsFlyCost = 20;

bool matchesConfiguredHeroBonus(const Bonus & installed, const Bonus & configured)
{
	// Only local rows with this exact producer and type are candidates. In
	// particular, do not serialize or replace unrelated primary-skill rows.
	if(installed.source != configured.source || installed.sid != configured.sid
		|| installed.duration != configured.duration || installed.type != configured.type
		|| installed.customIconPath != configured.customIconPath || installed.bonusOwner != configured.bonusOwner)
		return false;
	if(static_cast<bool>(installed.propagationUpdater) != static_cast<bool>(configured.propagationUpdater)
		|| (installed.propagationUpdater
			&& installed.propagationUpdater->toJsonNode() != configured.propagationUpdater->toJsonNode()))
		return false;
	return installed.toJsonNode() == configured.toJsonNode();
}

std::optional<SpellID> authoredRemainingSpellReplacement(const CGHeroInstance & hero, SpellID source)
{
	if(!hero.getHeroType())
		return std::nullopt;
	return newHorizonsHeroes::authoredRemainingSpellReplacement(*hero.getHeroType(), hero.getPrimaryGrowthRules(), hero.getMagicRules(), source);
}

std::optional<SpellID> authoredDamageSpellReplacement(const CGHeroInstance & hero, SpellID source)
{
	if(!hero.getHeroType())
		return std::nullopt;
	return newHorizonsHeroes::authoredDamageSpellReplacement(*hero.getHeroType(), hero.getPrimaryGrowthRules(), hero.getMagicRules(), source);
}

std::optional<SpellID> authoredNonDamageSpellReplacement(const CGHeroInstance & hero, SpellID source)
{
	if(!hero.getHeroType())
		return std::nullopt;
	return newHorizonsHeroes::authoredNonDamageSpellReplacement(*hero.getHeroType(), hero.getPrimaryGrowthRules(), hero.getMagicRules(), source);
}


std::string damageSpellSpecialtyMarker(HeroTypeID heroType, SpellID spell)
{
	return "new-horizons:damage-spell-specialty:" + std::to_string(heroType.getNum()) + ":"
		+ std::to_string(spell.getNum());
}

std::string nonDamageSpellSpecialtyMarker(HeroTypeID heroType, SpellID spell)
{
	return "new-horizons:non-damage-spell-specialty:" + std::to_string(heroType.getNum()) + ":"
		+ std::to_string(spell.getNum());
}

const ArtifactID & spellbindersHatArtifactID()
{
	static const ArtifactID result(ArtifactID::decode("core:spellbindersHat"));
	return result;
}

const ArtifactID & bootsOfLevitationArtifactID()
{
	static const ArtifactID result(ArtifactID::decode("core:bootsOfLevitation"));
	return result;
}

const ArtifactID & angelWingsArtifactID()
{
	static const ArtifactID result(ArtifactID::decode("core:angelWings"));
	return result;
}

const SpellID & waterWalkSpellID()
{
	static const SpellID result(SpellID::WATER_WALK);
	return result;
}

const SpellID & flySpellID()
{
	static const SpellID result(SpellID::FLY);
	return result;
}

bool usesCurrentAdventureMovementArtifactRules(const JsonNode & rules)
{
	return newHorizonsMagic::rulesActive(rules)
		&& rules["rulesetVersion"].Integer() >= newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION;
}

bool isSpellbindersHatLevelGrant(const Bonus & bonus)
{
	return bonus.source == BonusSource::ARTIFACT
		&& bonus.sid == BonusSourceID(spellbindersHatArtifactID());
}

bool hasSavedV3VariantDeclaration(const JsonNode & rules, SpellID spellId)
{
	if(!rules.isStruct()
		|| rules["rulesetVersion"].getType() != JsonNode::JsonType::DATA_INTEGER
		|| rules["rulesetVersion"].Integer() != newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION)
		return false;

	const auto * spell = spellId.toSpell();
	if(!spell || !spell->isCommonHeroSpell() || !rules["spells"].isStruct())
		return false;

	const auto found = rules["spells"].Struct().find(spell->getJsonKey());
	return found != rules["spells"].Struct().end()
		&& found->second.isStruct()
		&& found->second.Struct().contains("variant");
}

void appendSavedVariantGrants(const CGHeroInstance & hero, std::set<SpellID> & result)
{
	const auto & rules = hero.getMagicRules();
	if(!rules.isStruct() || !rules["spells"].isStruct())
		return;

	for(const auto & [identity, row] : rules["spells"].Struct())
	{
		if(!row.isStruct() || !row.Struct().contains("variant"))
			continue;

		const SpellID spell(SpellID::decode(identity));
		if(spell.getNum() >= 0 && hero.isSpellInscribedForCasting(spell))
			result.insert(spell);
	}
}
}

const ui32 CGHeroInstance::NO_PATROLLING = std::numeric_limits<ui32>::max();

void CGHeroPlaceholder::serializeJsonOptions(JsonSerializeFormat & handler)
{
	serializeJsonOwner(handler);
	
	bool isHeroType = heroType.has_value();
	handler.serializeBool("placeholderType", isHeroType, false);
	
	if(!handler.saving)
	{
		if(isHeroType)
			heroType = HeroTypeID::NONE;
		else
			powerRank = 0;
	}
	
	if(isHeroType)
		handler.serializeId("heroType", heroType.value(), HeroTypeID::NONE);
	else
		handler.serializeInt("powerRank", powerRank.value());
}

FactionID CGHeroInstance::getFactionID() const
{
	return getHeroClass()->faction;
}

const IBonusBearer* CGHeroInstance::getBonusBearer() const
{
	return this;
}

bool CGHeroInstance::isNativeTerrain(TerrainId terrain) const
{
	if(usesNewHorizonsMovement())
		return hasNewHorizonsTerrainAffinity(terrain);

	for(const auto & stack : stacks)
		if(!stack.second->isNativeTerrain(terrain))
			return false;
	return true;
}

bool CGHeroInstance::usesNewHorizonsMovement() const
{
	return newHorizonsHeroes::usesRules(capabilityRules);
}

bool CGHeroInstance::isNewHorizonsAdventureMovementArtifactBonus(const Bonus & bonus) const
{
	const auto & rules = getMagicRules();
	if(!usesCurrentAdventureMovementArtifactRules(rules) || bonus.source != BonusSource::ARTIFACT)
		return false;

	if(bonus.type == BonusType::WATER_WALKING
		&& bonus.sid == BonusSourceID(bootsOfLevitationArtifactID()))
		return newHorizonsMagic::isAdventureSpell(rules, waterWalkSpellID());

	if(bonus.type == BonusType::FLYING_MOVEMENT
		&& bonus.sid == BonusSourceID(angelWingsArtifactID()))
		return newHorizonsMagic::isAdventureSpell(rules, flySpellID());

	return false;
}

bool CGHeroInstance::hasNewHorizonsTerrainAffinity(TerrainId terrain,
	const CCreatureSet * projectedArmy) const
{
	if(!usesNewHorizonsMovement())
		return false;

	// Qualify the base implementation because CGHeroInstance::isNativeTerrain is
	// the legacy army-wide override. A projected roster is intentionally used only
	// for this affinity decision; movement pools remain the hero's own values.
	const CCreatureSet & army = projectedArmy ? *projectedArmy : *this;
	return newHorizonsMovement::terrainAffinity(AFactionMember::isNativeTerrain(terrain), army.Slots(),
		[terrain](const auto & stack) { return stack.second->isNativeTerrain(terrain); });
}

bool CGHeroInstance::isCoastVisitable() const
{
	return true;
}

bool CGHeroInstance::isBlockedVisitable() const
{
	return true;
}

BattleField CGHeroInstance::getBattlefield() const
{
	return BattleField::NONE;
}

ui8 CGHeroInstance::getSecSkillLevel(const SecondarySkill & skill) const
{
	for(const auto & elem : secSkills)
		if(elem.first == skill)
			return elem.second;
	return 0;
}

void CGHeroInstance::setSecSkillLevel(const SecondarySkill & which, int val, ChangeValueMode mode)
{
	int currentLevel = getSecSkillLevel(which);
	int newLevel = mode == ChangeValueMode::ABSOLUTE ? val : currentLevel + val;
	int newLevelClamped = std::clamp<int>(newLevel, MasteryLevel::NONE, MasteryLevel::EXPERT);

	if (currentLevel == newLevelClamped)
		return; // no change

	if (newLevelClamped == 0) // skill removal
	{
		vstd::erase_if(secSkills,  [which](const std::pair<SecondarySkill, ui8>& pair) { return pair.first == which; });
	}
	else if(currentLevel == 0) // gained new skill
	{
		// Explicitly set skills are mutually exclusive with the (NONE, -1) "use hero type
		// default skills" marker. Leaving the marker in place makes the hero serialize as
		// having default skills, silently discarding every skill set here - see
		// serializeJsonOptions().
		vstd::erase_if(secSkills, [](const std::pair<SecondarySkill, ui8> & pair) { return pair.first == SecondarySkill::NONE; });
		secSkills.emplace_back(which, newLevelClamped);
	}
	else
	{
		for (auto & elem : secSkills)
		{
			if(elem.first == which)
				elem.second = newLevelClamped;
		}
	}

	// Rank changes can enable/disable Intelligence even if the skill has no bonuses.
	spellPointCapacityRevision.reset();
	updateSkillBonus(which, newLevelClamped);
	if(which == SecondarySkill::ARTILLERY || which == SecondarySkill::LOGISTICS)
		refreshMasteryBonuses();
}

int3 CGHeroInstance::convertToVisitablePos(const int3 & position) const
{
	return position - getVisitableOffset();
}

int3 CGHeroInstance::convertFromVisitablePos(const int3 & position) const
{
	return position + getVisitableOffset();
}

bool CGHeroInstance::canLearnSkill() const
{
	return secSkills.size() < cb->getSettings().getInteger(EGameSettings::HEROES_SKILL_PER_HERO);
}

bool CGHeroInstance::canLearnSkill(const SecondarySkill & which) const
{
	if ( !canLearnSkill())
		return false;

	if (!cb->isAllowed(which))
		return false;

	if (getSecSkillLevel(which) > 0)
		return false;

	// New Horizons stores an explicit allowlist/weight table in each hero's
	// resolved rules snapshot.  A zero weight is an intentional ban, while an
	// unknown skill must not fall through to legacy class probabilities once a
	// canonical table is active.  This also keeps retired skills such as
	// Mysticism from becoming ordinary level-up choices.
	if(compiledDevelopment() && compiledDevelopment()->isExcludedSkill(which))
		return false;
	if(compiledDevelopment()->usesSkillOfferWeights())
	{
		const auto weight = compiledDevelopment()->skillOfferWeight(which);
		return weight.has_value() && *weight > 0;
	}

	if (getHeroClass()->secSkillProbability.count(which) == 0)
		return false;

	if (getHeroClass()->secSkillProbability.at(which) == 0)
		return false;

	return true;
}

int CGHeroInstance::movementPointsRemaining() const
{
	return movement;
}

void CGHeroInstance::setMovementPoints(int points)
{
	if(getBonusBearer()->hasBonusOfType(BonusType::UNLIMITED_MOVEMENT))
		movement = 1000000;
	else
		movement = std::max(0, points);
}

ItemDay CGHeroInstance::getItemDay() const
{
	auto result = itemDay ? *itemDay : newHorizonsItemDay::recordOfDay(*this);
	if(!result.worn)
		result.worn = newHorizonsItemDay::wornItems(*this);
	return result;
}

bool CGHeroInstance::wasWornAtDawn(ArtifactID item) const
{
	return !itemDay || !itemDay->worn || itemDay->worn->contains(item);
}

bool CGHeroInstance::acceptsBonus(const Bonus & bonus) const
{
	return newHorizonsItemDay::servesWearer(*this, bonus);
}

void CGHeroInstance::recordItemDay(std::optional<ItemDay> day)
{
	itemDay = std::move(day);
}

int CGHeroInstance::movementPointsLimit() const
{
	auto layer = inBoat() ? getBoat()->layer : EPathfindingLayer::LAND;
	return getTurnInfo(0)->getMaxMovePoints(layer);
}

int CGHeroInstance::getLowestCreatureSpeed() const
{
	if(stacksCount() != 0)
	{
		int minimalSpeed = std::numeric_limits<int>::max();
		//TODO? should speed modifiers (eg from artifacts) affect hero movement?
		for(const auto & slot : Slots())
			minimalSpeed = std::min(minimalSpeed, static_cast<int>(slot.second->getMovementRange()));

		return minimalSpeed;
	}
	else
	{
		if(commander && commander->alive)
			return static_cast<int>(commander->getMovementRange());
	}

	return 10;
}

std::unique_ptr<TurnInfo> CGHeroInstance::getTurnInfo(int days, const CCreatureSet * projectedArmy) const
{
	return std::make_unique<TurnInfo>(turnInfoCache.get(), this, days, projectedArmy);
}

int CGHeroInstance::movementPointsLimitCached(const EPathfindingLayer & layer, const TurnInfo * ti) const
{
	if (layer == EPathfindingLayer::LAND)
		return ti->getMovePointsLimitLand();
	else if (layer == EPathfindingLayer::SAIL)
		return ti->getMovePointsLimitWater();
	else if (layer == EPathfindingLayer::AVIATE)
		return ti->getMovePointsLimitAir();
	else
	{
		logGlobal->error("CGHeroInstance::movementPointsLimitCached: invalid layer %d", static_cast<int>(layer));
		return ti->getMovePointsLimitLand();
	}
}

CGHeroInstance::CGHeroInstance(IGameInfoCallback * cb)
	: CArmedInstance(cb, BonusNodeType::HERO, false),
	CArtifactSet(cb),
	tacticFormationEnabled(true),
	openingStance(heroCommands::DEFAULT_OPENING_STANCE),
	inTownGarrison(false),
	moveDir(4),
	movement(UNINITIALIZED_MOVEMENT),
	level(1),
	exp(UNINITIALIZED_EXPERIENCE),
	gender(EHeroGender::DEFAULT),
	primarySkills(this),
	magicSchoolMastery(this),
	turnInfoCache(std::make_unique<TurnInfoCache>(this)),
	manaPerKnowledgeCached(this, Selector::type()(BonusType::MANA_PER_KNOWLEDGE_PERCENTAGE))
{
	ID = Obj::HERO;
	secSkills.emplace_back(SecondarySkill::NONE, -1);
}

PlayerColor CGHeroInstance::getOwner() const
{
	return tempOwner;
}

const CHeroClass * CGHeroInstance::getHeroClass() const
{
	return getHeroType()->heroClass;
}

HeroClassID CGHeroInstance::getHeroClassID() const
{
	auto heroType = getHeroTypeID();
	if (heroType.hasValue())
		return getHeroType()->heroClass->getId();
	else
		return HeroClassID();
}

const CHero * CGHeroInstance::getHeroType() const
{
	return getHeroTypeID().toHeroType();
}

newHorizonsHeroes::SpecialtyPresentation CGHeroInstance::getSpecialtyPresentation() const
{
	const auto * heroType = getHeroType();
	if(!heroType)
		return {};
	return newHorizonsHeroes::resolveSpecialtyPresentation(*heroType, primaryGrowthRules, getMagicRules(),
		heroType->creatureLineSpecialtyAlias ? std::optional<CreatureID>(getCreatureLineSpecialtyTarget())
			: std::nullopt, this);
}

std::string CGHeroInstance::getSpecialtyDescriptionTranslated() const
{
	return getSpecialtyPresentation().description;
}

int CGHeroInstance::getDamageSpellSpecialtyBonusPercent(SpellID spell) const
{
	const auto rules = compiledDevelopment()->damageSpell;
	const CHero * heroType = getHeroType();
	if(!rules || !heroType)
		return 0;

	const std::string marker = damageSpellSpecialtyMarker(heroType->getId(), spell);
	const auto & localBonuses = getExportedBonusList();
	const bool converted = std::ranges::any_of(localBonuses, [&marker](const auto & bonus)
	{
		return bonus && bonus->stacking == marker;
	});
	return converted ? rules->componentPercent : 0;
}

int CGHeroInstance::getNonDamageSpellSpecialtyBonusPercent(SpellID spell) const
{
	const auto rules = compiledDevelopment()->nonDamageSpell;
	const CHero * heroType = getHeroType();
	if(!rules || !heroType || std::ranges::find(rules->spells, spell) == rules->spells.end())
		return 0;

	const std::string marker = nonDamageSpellSpecialtyMarker(heroType->getId(), spell);
	const auto & localBonuses = getExportedBonusList();
	const bool converted = std::ranges::any_of(localBonuses, [&marker](const auto & bonus)
	{
		return bonus && bonus->stacking == marker;
	});
	return converted ? rules->componentPercent : 0;
}

int CGHeroInstance::getSkillSpecialtyCoreBonusPercent(SecondarySkill skill) const
{
	const CHero * heroType = getHeroType();
	if(!heroType)
		return 0;

	// Only a saved local conversion marker can make this query contribute.
	// Capture/init/load validate policy independently of this negative fast path.
	const std::string marker = newHorizonsHeroes::skillSpecialtyMarker::key(heroType->getId(), skill);
	const auto & localBonuses = getExportedBonusList();
	if(std::ranges::none_of(localBonuses, [&marker](const auto & bonus)
	{
		return bonus && bonus->stacking == marker;
	}))
		return 0;

	const int percent = compiledDevelopment()->skillSpecialtyCoreBonusPercent(skill);
	if(percent == 0)
		return 0;
	if(heroType->navigationSpecialtyProducer
		&& !compiledDevelopment()->usesNavigationStartReplacement())
		return 0;
	return percent;
}

HeroTypeID CGHeroInstance::getHeroTypeID() const
{
	if (ID == Obj::RANDOM_HERO)
		return HeroTypeID::NONE;
	return HeroTypeID(getObjTypeIndex().getNum());
}

void CGHeroInstance::setHeroType(HeroTypeID heroType)
{
	subID = heroType;
}

bool CGHeroInstance::isGarrisoned() const
{
	return inTownGarrison;
}

const CGTownInstance * CGHeroInstance::getVisitedTown() const
{
	if (!visitedTown.hasValue())
		return nullptr;

	return cb->getTown(visitedTown);
}

CGTownInstance * CGHeroInstance::getVisitedTown()
{
	if (!visitedTown.hasValue())
		return nullptr;

	return dynamic_cast<CGTownInstance*>(cb->gameState().getObjInstance(visitedTown));
}

void CGHeroInstance::setVisitedTown(const CGTownInstance * town, bool garrisoned)
{
	if (town)
		visitedTown = town->id;
	else
		visitedTown = {};

	inTownGarrison = garrisoned;
}

const CCommanderInstance * CGHeroInstance::getCommander() const
{
	return commander.get();
}

CCommanderInstance * CGHeroInstance::getCommander()
{
	return commander.get();
}

void CGHeroInstance::initObj(IGameRandomizer & gameRandomizer)
{
	if (ID == Obj::HERO)
		updateAppearance();
}

void CGHeroInstance::initHero(IGameRandomizer & gameRandomizer, const HeroTypeID & SUBID, bool isFake)
{
	subID = SUBID.getNum();
	initHero(gameRandomizer, isFake);
}

TObjectTypeHandler CGHeroInstance::getObjectHandler() const
{
	if (ID == Obj::HERO)
		return LIBRARY->objtypeh->getHandlerFor(ID, getHeroClass()->getIndex());
	else // prison or random hero
		return LIBRARY->objtypeh->getHandlerFor(ID, 0);
}

void CGHeroInstance::updateAppearance()
{
	auto handler = LIBRARY->objtypeh->getHandlerFor(Obj::HERO, getHeroClass()->getIndex());
	auto terrain = cb->getTile(visitablePos())->getTerrainID();
	auto app = handler->getOverride(terrain, this);
	if (app)
		appearance = app;
}

void CGHeroInstance::initHero(IGameRandomizer & gameRandomizer, bool isFake)
{
	assert(validTypes(true));
	const bool creationInitialization = captureInitialDevelopmentRules(isFake);
	// A map file in JSON counts the levels of its experience while it is read, before the hero
	// has any rules to take them by. A new hero takes them below, with all that they give.
	if(creationInitialization)
		level = 1;

	if (gender == EHeroGender::DEFAULT)
		gender = getHeroType()->gender;

	if (ID == Obj::HERO)
	{
		auto handler = LIBRARY->objtypeh->getHandlerFor(Obj::HERO, getHeroClass()->getIndex());
		appearance = handler->getTemplates().front();
	}

	if(!vstd::contains(spells, SpellID::PRESET))
	{
		// hero starts with default spells
		for(const auto & spellID : getHeroType()->spells)
		{
			if(creationInitialization)
				if(const auto replacement = newHorizonsHeroes::startingHeroSpellReplacement(
					*getHeroType(), primaryGrowthRules, getMagicRules(), spellID))
				{
					spells.insert(*replacement);
					continue;
				}
			if(newHorizonsMagic::isAdventureSpell(getMagicRules(), spellID)
				&& !newHorizonsMagic::spellAvailableForOrdinaryAcquisition(getMagicRules(), spellID))
				continue;
			if(!newHorizonsMagic::rulesActive(getMagicRules())
				|| newHorizonsMagic::spellAllowedByHeroRoster(getMagicRules(), spellID))
				spells.insert(spellID);
		}
	}
	else //remove placeholder
		spells -= SpellID::PRESET;
	if(creationInitialization) // Cuthbert's Pariah mirrors his starting Light spells.
		for(const auto & mirror : newHorizonsHeroes::pariahMirrorSpells(*this, spells, gameRandomizer.getDefault(), true))
			spells.insert(mirror);
	if(creationInitialization) // Specialists created at a spell-grant level begin with that spell.
	{
		newHorizonsHeroes::learnStormLordSpells(*this);
		newHorizonsHeroes::learnStonefallSpells(*this);
	}

	initializeBasicStartingEquipment(isFake);

	if(!hasBonusFrom(BonusSource::HERO_BASE_SKILL))
	{
		const auto primaryProfile = usesPrimaryGrowth()
			? std::optional<newHorizonsHeroes::PrimaryProfile>(*compiledDevelopment()->profile())
			: std::nullopt;
		for(int g=0; g<GameConstants::PRIMARY_SKILLS; ++g)
		{
			const auto initial = primaryProfile
				? primaryProfile->baseAtLevel(1)[g]
				: getHeroClass()->primarySkillInitial[g];
			pushPrimSkill(static_cast<PrimarySkill>(g), initial);
		}
	}
	const bool defaultSecondarySkills = secSkills.size() == 1
		&& secSkills[0] == std::pair<SecondarySkill,ui8>(SecondarySkill::NONE, -1);
	if(creationInitialization && defaultSecondarySkills)
		captureDefaultCreatureLineTarget();
	const auto startingDevelopment = creationInitialization && defaultSecondarySkills
		? newHorizonsHeroes::startingDevelopmentProfile(primaryGrowthRules, perkState,
			getHeroTypeID(), getHeroClass()->getId())
		: std::nullopt;
	if(defaultSecondarySkills) //set secondary skills to default
		secSkills = startingDevelopment ? startingDevelopment->skills
			: newHorizonsQuartermaster::prototypeSkillsForRoster(*this, getHeroType()->secSkillsInit);
	// New Horizons starting migration is a creation rule. A binary/crossover
	// snapshot marks its resolved rules as captured (or leaves them empty for a
	// legacy hero); never reinterpret that saved roster against newly-installed
	// module defaults when initHero is called again.
	// A validated explicit profile already contains its class-legal parents and
	// own faction rank. Legacy replacement must not erase its authored Wisdom.
	if(creationInitialization && !startingDevelopment && compiledDevelopment()->active())
	{
		secSkills = newHorizonsHeroes::migrateStartingSkills(primaryGrowthRules, getFactionID(), secSkills);
		secSkills = newHorizonsHeroes::applyStartingFactionSkill(primaryGrowthRules,
			getHeroClass()->isMagicHero(), getFactionID(), secSkills);
	}
	const CHero * heroType = getHeroType();
	// A revised Castle or Rampart specialty replaces the converted skill specialty.
	const auto skillSpecialties = newHorizonsHeroes::revisedSpecialtyRetiresHistorical(*this)
		? std::nullopt : compiledDevelopment()->skillSpecialty;
	const bool hasNavigationSpecialty = skillSpecialties && heroType->navigationSpecialtyProducer
		&& compiledDevelopment()->usesNavigationStartReplacement()
		&& std::ranges::find(skillSpecialties->skills, SecondarySkill(SecondarySkill::LOGISTICS)) != skillSpecialties->skills.end();
	if(creationInitialization && hasNavigationSpecialty)
	{
		// Specialty conversion is a fresh captured rule, independently of a
		// map's explicit development. Without Logistics there is no core
		// Movement component to increase; never auto-grant that map hero a parent.
		addNewBonus(newHorizonsHeroes::skillSpecialtyMarker::make(heroType->getId(), SecondarySkill(SecondarySkill::LOGISTICS)));
	}
	const bool hasSupportedSkillSpecialty = skillSpecialties.has_value()
		&& heroType->secondarySkillSpecialtyAlias
		&& std::ranges::find(skillSpecialties->skills, heroType->secondarySkillSpecialtyAlias->skill)
			!= skillSpecialties->skills.end();
	if(creationInitialization && hasSupportedSkillSpecialty
		&& getSkillSpecialtyCoreBonusPercent(heroType->secondarySkillSpecialtyAlias->skill) == 0)
	{
		// Starting heroes may already have enough experience to be leveled
		// automatically below. Install the saved marker before those rolls so
		// their core Skill-growth chance uses the same converted view as later
		// level-ups and the UI forecast.
		addNewBonus(newHorizonsHeroes::skillSpecialtyMarker::make(heroType->getId(), heroType->secondarySkillSpecialtyAlias->skill));
	}

	// Magic-school conversion is an independent saved magic-profile rule. Keep
	// applying it even when an old hero has no primary-growth snapshot.
	if(!getMagicRules().isNull() && !getMagicRules().Struct().empty())
	{
		std::vector<std::pair<SecondarySkill, ui8>> convertedSkills;
		for(const auto & [skill, rank] : secSkills)
		{
			const auto converted = newHorizonsMagic::replacementSkill(getMagicRules(), skill);
			auto existing = std::find_if(convertedSkills.begin(), convertedSkills.end(),
				[converted](const auto & value) { return value.first == converted; });
			if(existing == convertedSkills.end())
				convertedSkills.emplace_back(converted, rank);
			else
				existing->second = std::max(existing->second, rank);
		}
		secSkills = std::move(convertedSkills);
	}

	if(cb)
		leadershipModeContent::resolveStartingSkills(cb->getLeadershipMode(), secSkills);

	// Authored New Horizons hero prototypes may select active perks at
	// creation. The selection is stored in the hero state, so it is not
	// repeated when loading a saved hero or when legacy rules are active.
	if(creationInitialization && newHorizonsHeroes::usesPerkRules(perkState.getRules()))
	{
		newHorizonsHeroes::initializeStartingHeroPerks(perkState, primaryGrowthRules, getHeroTypeID(),
			startingDevelopment ? startingDevelopment->perks : std::vector<newHorizonsHeroes::PerkSelection>{},
			newHorizonsQuartermaster::prototypePerksForRoster(*this, getHeroType()->startingPerks),
			[this](const std::string & skill){ return getPerkSkillRank(skill); });
	}

	if(creationInitialization)
		initializeCommandProgression();
	setFormation(EArmyFormation::LOOSE);
	if (!stacksCount()) //standard army//initial army
	{
		initArmy(gameRandomizer.getDefault());
	}
	initializeDefaultStartingEquipment(creationInitialization);
	assert(validTypes());

	if (patrol.patrolling)
		patrol.initialPos = visitablePos();

	if(exp == UNINITIALIZED_EXPERIENCE)
	{
		initExp(gameRandomizer.getDefault());
	}
	else
	{
		levelUpAutomatically(gameRandomizer);
	}
	if(creationInitialization)
		normalizeStartingCommandArmy();

	// load base hero bonuses, TODO: per-map loading of base hero bonuses
	// must be done separately from global bonuses since recruitable heroes in taverns 
	// are not attached to global bonus node but need access to some global bonuses
	// e.g. MANA_PER_KNOWLEDGE_PERCENTAGE for correct preview and initial state after recruit	for(const auto & ob : LIBRARY->modh->heroBaseBonuses)
	// or MOVEMENT to compute initial movement before recruiting is finished
	const JsonNode & baseBonuses = cb->getSettings().getValue(EGameSettings::BONUSES_PER_HERO);
	std::vector<const Bonus *> matchedBaseBonuses;
	for(const auto & b : baseBonuses.Struct())
	{
		auto bonus = JsonUtils::parseBonus(b.second);
		bonus->source = BonusSource::HERO_BASE_SKILL;
		bonus->sid = BonusSourceID(id);
		bonus->duration = BonusDuration::PERMANENT;
		const auto & localBonuses = getExportedBonusList();
		const auto existing = std::find_if(localBonuses.begin(), localBonuses.end(), [&](const auto & candidate)
		{
			return candidate && !vstd::contains(matchedBaseBonuses, candidate.get())
				&& matchesConfiguredHeroBonus(*candidate, *bonus);
		});
		if(existing != localBonuses.end())
			matchedBaseBonuses.push_back(existing->get());
		else
		{
			// Match each configured row once, preserving deliberate duplicate rows.
			matchedBaseBonuses.push_back(bonus.get());
			addNewBonus(bonus);
		}
	}

	if (cb->getSettings().getBoolean(EGameSettings::MODULE_COMMANDERS) && !commander && getHeroClass()->commander.hasValue())
	{
		commander = std::make_unique<CCommanderInstance>(cb, getHeroClass()->commander);
		commander->setArmy(getArmy()); //TODO: separate function for setting commanders
		commander->giveTotalStackExperience(exp); //after our exp is set
	}

	//copy active (probably growing) bonuses from hero prototype to hero object
	const bool convertsCreatureLineSpecialty = newHorizonsHeroes::usesConvertedCreatureSpecialty(this)
		&& heroType->creatureLineSpecialtyAlias.has_value();
	const bool convertsDamageSpellSpecialty = compiledDevelopment()->damageSpell.has_value();
	const auto nonDamageSpellSpecialtyRules = compiledDevelopment()->nonDamageSpell;
	const bool convertsNonDamageSpellSpecialty = nonDamageSpellSpecialtyRules.has_value();
	const bool convertsSkillSpecialty = hasSupportedSkillSpecialty
		&& getSkillSpecialtyCoreBonusPercent(heroType->secondarySkillSpecialtyAlias->skill) > 0;
	for(const std::shared_ptr<Bonus> & b : heroType->specialty)
	{
		if(newHorizonsHeroes::retiresSpecialtyBonus(*this, *b))
			continue;
		if(hasNavigationSpecialty && b == heroType->navigationSpecialtyProducer
			&& getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::LOGISTICS)) > 0)
		{
			// GROWS_WITH_LEVEL replaces val outright, so zero val alone would
			// retain the retired sea-Movement bonus. Suppress only this local copy.
			auto converted = std::make_shared<Bonus>(*b);
			converted->val = 0;
			converted->updater.reset();
			converted->stacking = "new-horizons:navigation-specialty-inert:" + std::to_string(heroType->getId().getNum());
			if(std::ranges::none_of(getExportedBonusList(), [&converted](const auto & local)
				{ return local && local->stacking == converted->stacking; }))
				addNewBonus(converted);
			continue;
		}
		if(convertsCreatureLineSpecialty
			&& std::ranges::find(heroType->creatureLineSpecialtyAlias->bonuses, b)
				!= heroType->creatureLineSpecialtyAlias->bonuses.end())
			continue;
		const auto successor = std::ranges::find_if(heroType->spellSpecialtySuccessorProducers,
			[&b](const auto & producer) { return producer.bonus == b; });
		if(heroType->getJsonKey() == "core:daremyth"
			&& compiledDevelopment()->fortuneChild
			&& successor != heroType->spellSpecialtySuccessorProducers.end()
			&& successor->source == SpellID::FORTUNE)
		{
			const std::string marker = "new-horizons:fortune-child:" + std::to_string(heroType->getId().getNum());
			if(creationInitialization)
			{
				auto converted = std::make_shared<Bonus>(*b);
				converted->type = BonusType::LUCK;
				converted->valType = BonusValueType::ADDITIVE_VALUE;
				converted->subtype = BonusSubtypeID();
				converted->parameters.reset();
				converted->val = 0;
				converted->stacking = marker;
				addNewBonus(converted);
				refreshFortuneChildSpecialtyBonus();
				continue;
			}
			if(std::ranges::any_of(getExportedBonusList(), [&marker](const auto & bonus)
				{ return bonus && bonus->stacking == marker; }))
				continue;
		}
		if(successor != heroType->spellSpecialtySuccessorProducers.end())
			if(const auto target = authoredRemainingSpellReplacement(*this, successor->source))
			{
				const std::string marker = successor->damage
					? damageSpellSpecialtyMarker(heroType->getId(), *target)
					: nonDamageSpellSpecialtyMarker(heroType->getId(), *target);
				// Saved/reinitialized instances retain their captured local marker;
				// this opt-in never reinterprets an already-created legacy hero.
				if(creationInitialization)
				{
					auto converted = std::make_shared<Bonus>(*b);
					// A marker is not a zero-valued legacy enchant: a fixed-value
					// enchant with value zero would still overwrite later Fortune.
					converted->type = BonusType::NONE;
					converted->val = 0;
					converted->parameters = std::make_shared<BonusParameters>(std::vector<int32_t>{0});
					converted->stacking = marker;
					addNewBonus(converted);
					continue;
				}
				if(std::ranges::any_of(getExportedBonusList(), [&marker](const auto & existing)
					{ return existing->stacking == marker; }))
					continue;
			}
		if(convertsDamageSpellSpecialty)
		{
			const auto producer = std::ranges::find_if(heroType->damageSpellSpecialtyProducers,
				[&b](const auto & candidate)
				{
					return candidate.bonus == b;
				});
			const auto replacement = producer != heroType->damageSpellSpecialtyProducers.end()
				? authoredDamageSpellReplacement(*this, producer->spell) : std::nullopt;
			if(producer != heroType->damageSpellSpecialtyProducers.end()
				&& (producer->spell != SpellID::SLAYER || replacement))
			{
				if(!producer->supported)
					throw std::runtime_error("New Horizons cannot convert a damage-spell specialty with limiters, updaters, propagation, or a non-base value type");
				auto converted = std::make_shared<Bonus>(*b);
				converted->val = 0;
				const auto target = replacement.value_or(producer->spell);
				converted->stacking = damageSpellSpecialtyMarker(heroType->getId(), target);
				if(replacement)
				{
					converted->type = BonusType::SPECIFIC_SPELL_DAMAGE;
					converted->subtype = BonusSubtypeID(target);
					converted->parameters.reset();
				}
				addNewBonus(converted);
				continue;
			}
		}
		if(convertsNonDamageSpellSpecialty)
		{
			const auto producer = std::ranges::find_if(heroType->nonDamageSpellSpecialtyProducers,
				[this, &b, &nonDamageSpellSpecialtyRules](const auto & candidate)
				{
					return candidate.bonus == b
						&& (std::ranges::find(nonDamageSpellSpecialtyRules->spells, candidate.spell)
							!= nonDamageSpellSpecialtyRules->spells.end()
							|| authoredNonDamageSpellReplacement(*this, candidate.spell).has_value());
				});
			if(producer != heroType->nonDamageSpellSpecialtyProducers.end())
			{
				if(!producer->supported)
					throw std::runtime_error("New Horizons cannot convert a non-damage spell specialty with limiters, updaters, propagation, or a non-base value type");
				if(newHorizonsHeroes::chosenStartingSpellReplacement(primaryGrowthRules, getMagicRules(),
					heroType->getJsonKey(), producer->spell))
					continue;
				auto converted = std::make_shared<Bonus>(*b);
				converted->val = 0;
				const auto target = authoredNonDamageSpellReplacement(*this, producer->spell).value_or(producer->spell);
				converted->stacking = nonDamageSpellSpecialtyMarker(heroType->getId(), target);
				// Peculiar enchants read their parameters, not val. An explicit
				// zero prevents the legacy tier fallback without changing the
				// shared prototype or marker-free historical producers.
				if(producer->spell == SpellID::HASTE
					|| target.toSpell()->getJsonKey() == newHorizonsMagic::SHADOW_FRAILTY_SPELL
					|| target.toSpell()->getJsonKey() == "new-horizons:hydrasVitality"
					|| target.toSpell()->getJsonKey() == "new-horizons:guardianSpirit"
					|| (producer->spell == SpellID::PRAYER && heroType->getJsonKey() == "core:loynis"
						&& target.toSpell()->getJsonKey() == "new-horizons:crusade")
					|| (producer->spell == SpellID::BLOODLUST && heroType->getJsonKey() == "core:inteus"
						&& target.toSpell()->getJsonKey() == "new-horizons:crusade"))
					converted->parameters = std::make_shared<BonusParameters>(std::vector<int32_t>{0});
				addNewBonus(converted);
				continue;
			}
		}
		if(convertsSkillSpecialty
			&& std::ranges::find(heroType->secondarySkillSpecialtyAlias->bonuses, b)
				!= heroType->secondarySkillSpecialtyAlias->bonuses.end())
			continue;
		addNewBonus(b);
	}
	if(convertsCreatureLineSpecialty || preparedCreatureMechanics || newHorizonsConfluxCombat::replacesGeneric(this))
		refreshCreatureLineSpecialtyBonuses(true);
	newHorizonsHeroes::refreshWheelOfFortune(*this);
	newHorizonsHeroes::installCastleSpecialtyBonuses(*this);
	newHorizonsHeroes::installFortressSpecialtyBonuses(*this);

	//initialize bonuses
	recreateSecondarySkillsBonuses();

	movement = movementPointsLimit();
	initializeSpellPoints(manaLimit()); //after all bonuses are taken into account, make sure this line is the last one
}

CGHeroInstance::~CGHeroInstance() = default;

bool CGHeroInstance::needsLastStack() const
{
	return true;
}

void CGHeroInstance::onHeroVisit(IGameEventCallback & gameEvents, const CGHeroInstance * h) const
{
	if(h == this) return; //exclude potential self-visiting

	if (ID == Obj::HERO)
	{
		if( cb->getPlayerRelations(tempOwner, h->tempOwner) != PlayerRelations::ENEMIES)
		{
			//exchange
			gameEvents.heroExchange(h->id, id);
		}
		else //battle
		{
			if(getVisitedTown()) //we're in town
				getVisitedTown()->onHeroVisit(gameEvents, h); //town will handle attacking
			else
				gameEvents.startBattle(h,	this);
		}
	}
	else if(ID == Obj::PRISON)
	{
		if (cb->getHeroCount(h->tempOwner, false) < cb->getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP))//free hero slot
		{
			//update hero parameters
			SetMovePoints smp;
			smp.hid = id;

			gameEvents.setManaPoints(id, manaLimit());

			ObjectInstanceID boatId;
			const auto boatPos = visitablePos();
			if (cb->getTile(boatPos)->isWater())
			{
				if (!inBoat())
				{
					//Create a new boat for hero
					gameEvents.createBoat(boatPos, getBoatType(), h->getOwner());
					boatId = cb->getTopObj(boatPos)->id;
				}
			}
			smp.val = movementPointsLimit();
			smp.dailyLimitRefill = true;
			gameEvents.giveHero(id, h->tempOwner, boatId); //recreates def and adds hero to player
			gameEvents.setObjPropertyID(id, ObjProperty::ID, Obj(Obj::HERO)); //set ID to 34 AFTER hero gets correct flag color
			gameEvents.setMovePoints (&smp);

			h->showInfoDialog(gameEvents, 102);
		}
		else //already 8 wandering heroes
		{
			h->showInfoDialog(gameEvents, 103);
		}
	}
}

MetaString CGHeroInstance::getObjectName() const
{
	if(ID == Obj::PRISON)
		return MetaString::createFromTextID(getObjectNameTextID());

	MetaString hoverName;
	hoverName.appendTextID("core.genrltxt.15");
	hoverName.replaceTextID(getNameTextID());
	hoverName.replaceTextID(getClassNameTextID());
	return hoverName;
}

MetaString CGHeroInstance::getHoverText(PlayerColor player) const
{
	MetaString hoverText = CArmedInstance::getHoverText(player);
	hoverText.append(getMovementPointsTextIfOwner(player));
	return hoverText;
}

MetaString CGHeroInstance::getMovementPointsTextIfOwner(PlayerColor player) const
{
	MetaString output;
	if(player == getOwner())
	{
		output.appendRawString(" ");
		output.appendTextID("vcmi.adventureMap.movementPointsHeroInfo");
		output.replaceTokenNumber("%POINTS", movementPointsLimit());
		output.replaceTokenNumber("%REMAINING", movementPointsRemaining());
	}

	return output;
}

ui8 CGHeroInstance::maxlevelsToMagicSchool() const
{
	return getHeroClass()->isMagicHero() ? 3 : 4;
}
ui8 CGHeroInstance::maxlevelsToWisdom() const
{
	return getHeroClass()->isMagicHero() ? 3 : 6;
}

void CGHeroInstance::pickRandomObject(IGameRandomizer & gameRandomizer)
{
	assert(ID == Obj::HERO || ID == Obj::PRISON || ID == Obj::RANDOM_HERO);

	if (ID == Obj::RANDOM_HERO)
	{
		auto selectedHero = cb->gameState().pickNextHeroType(gameRandomizer.getDefault(), getOwner());

		ID = Obj::HERO;
		subID = selectedHero;
		randomizeArmy(getHeroClass()->faction);
	}

	auto oldSubID = subID;

	// to find object handler we must use heroClass->id
	// after setType subID used to store unique hero identify id. Check issue 2277 for details
	// exclude prisons which should use appearance as set in map, via map editor or RMG
	if (ID != Obj::PRISON)
		setType(ID, getHeroClass()->getIndex());

	this->subID = oldSubID;
}

void CGHeroInstance::setPropertyDer(ObjProperty what, ObjPropertyID identifier)
{
	if(what == ObjProperty::PRIMARY_STACK_COUNT)
		setStackCount(SlotID(0), identifier.getNum());
	else if(what == ObjProperty::NEW_HORIZONS_LAND_SURVEYOR_LAST_WEEK)
		newHorizonsLandSurveyorLastWeek = std::max<int32_t>(-1, identifier.as<NumericID>().getNum());
	else if(what == ObjProperty::NEW_HORIZONS_HOARDER_LAST_WEEK)
	{
		const auto week = identifier.as<NumericID>().getNum();
		newHorizonsEstates::validateHoarderReceipt(week);
		if(week < newHorizonsHoarderLastWeek)
			throw std::runtime_error("Hoarder weekly receipt cannot move backward");
		newHorizonsHoarderLastWeek = week;
	}
	else if(what == ObjProperty::NEW_HORIZONS_PROSPECTOR_LAST_WEEK)
	{
		if(identifier != ObjPropertyID(NumericID(identifier.getNum())))
			throw std::runtime_error("Invalid New Horizons Prospector receipt identifier type");
		const auto week = identifier.as<NumericID>().getNum();
		if(week < -1)
			throw std::runtime_error("Invalid New Horizons Prospector receipt");
		newHorizonsProspectorLastWeek = week;
	}
}

bool CGHeroInstance::usesPrimaryGrowth() const
{
	return compiledDevelopment()->active();
}

std::optional<newHorizonsHeroes::PrimaryGrowthView> CGHeroInstance::getPrimaryGrowthView() const
{
	if(!usesPrimaryGrowth())
		return std::nullopt;
	newHorizonsHeroes::PrimaryGrowthView result;
	result.profile = *compiledDevelopment()->profile();
	for(int i = 0; i < GameConstants::PRIMARY_SKILLS; ++i)
	{
		result.base[i] = getBasePrimarySkillValue(PrimarySkill(i));
		result.modified[i] = getPrimSkillLevel(PrimarySkill(i));
	}
	result.extraGrowth = compiledDevelopment()->skillGrowthChances(
		[this](SecondarySkill skill) { return getSecSkillLevel(skill); });
	static const int newHorizonsArmorerSkill = SecondarySkill::decode("new-horizons:armorer");
	const int armorerSpecialtyPercent = getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ARMORER));
	if(newHorizonsArmorerSkill >= 0 && armorerSpecialtyPercent > 0)
		for(auto & opportunity : result.extraGrowth)
			if(opportunity.skill.getNum() == newHorizonsArmorerSkill
				&& opportunity.attribute == PrimarySkill::DEFENSE)
				opportunity.chancePercent = std::min(100,
					opportunity.chancePercent * (100 + armorerSpecialtyPercent) / 100);
	static const int newHorizonsOffenseSkill = SecondarySkill::decode("new-horizons:offense");
	const int offenseSpecialtyPercent = getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::OFFENCE));
	if(newHorizonsOffenseSkill >= 0 && offenseSpecialtyPercent > 0)
		for(auto & opportunity : result.extraGrowth)
			if(opportunity.skill.getNum() == newHorizonsOffenseSkill
				&& opportunity.attribute == PrimarySkill::ATTACK)
				opportunity.chancePercent = std::min(100,
					opportunity.chancePercent * (100 + offenseSpecialtyPercent) / 100);
	static const int newHorizonsArcherySkill = SecondarySkill::decode("new-horizons:archery");
	const int archerySpecialtyPercent = getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ARCHERY));
	if(newHorizonsArcherySkill >= 0 && archerySpecialtyPercent > 0)
		for(auto & opportunity : result.extraGrowth)
			if(opportunity.skill.getNum() == newHorizonsArcherySkill
				&& opportunity.attribute == PrimarySkill::ATTACK)
				opportunity.chancePercent = std::min(100,
					opportunity.chancePercent * (100 + archerySpecialtyPercent) / 100);
	result.lastGains = lastPrimaryGains;
	result.maximumPrimary = compiledDevelopment()->maximumPrimary();
	return result;
}

double CGHeroInstance::getArmyAttributeStrength() const
{
	return sqrt((1.0 + 0.05 * getPrimSkillLevel(PrimarySkill::ATTACK)) * (1.0 + 0.05 * getPrimSkillLevel(PrimarySkill::DEFENSE)));
}

double CGHeroInstance::getOrderStrength() const
{
	// Detached campaign previews have saved ratings but no world's command
	// rules. Do not dereference a missing callback or invent an Order.
	if(!cb)
		return 1.0;
	return heroCommands::stanceStrength(cb->getHeroCommandRules(), *this);
}

double CGHeroInstance::getFightingStrength() const
{
	return usesPrimaryGrowth() ? getArmyAttributeStrength() * getOrderStrength() : getArmyAttributeStrength();
}

double CGHeroInstance::getMagicStrength() const
{
	const auto & skillValues = primarySkills.getSkills();
	if (!hasSpellbook())
		return 1;
	bool atLeastOneCombatSpell = false;
	for (auto spell : spells)
	{
		if (spell.toSpell()->isCombat())
		{
			atLeastOneCombatSpell = true;
			break;
		}
	}
	if (!atLeastOneCombatSpell || manaLimit() <= 0)
		return 1;
	if(usesPrimaryGrowth())
	{
		const double fraction = static_cast<double>(getManaAvailable()) / manaLimit();
		const double power = static_cast<double>(heroAttributes::rating(*this, PrimarySkill::SPELL_POWER)) / getEffectPowerDivisor(nullptr);
		const double knowledge = heroAttributes::rating(*this, PrimarySkill::KNOWLEDGE) / 10.0;
		return sqrt((1.0 + 0.05 * knowledge * fraction) * (1.0 + 0.05 * power * fraction));
	}
	const double manaFraction = static_cast<double>(getManaAvailable()) / manaLimit();
	return sqrt((1.0 + 0.05*skillValues[PrimarySkill::KNOWLEDGE.getNum()] * manaFraction) * (1.0 + 0.05*skillValues[PrimarySkill::SPELL_POWER.getNum()] * manaFraction));
}

double CGHeroInstance::getHeroStrength() const
{
	if(usesPrimaryGrowth())
		// One Hero Action a round is an Order or a spell; Attack and Defense help the army all the time.
		return getArmyAttributeStrength() * std::max(getOrderStrength(), getMagicStrength());
	return getFightingStrength() * getMagicStrength();
}

uint64_t CGHeroInstance::getValueForDiplomacy() const
{
	// H3 formula for hero strength when considering diplomacy skill
	uint64_t armyStrength = getArmyStrengthPerceivedByOthers();
	return getFightingStrength() * armyStrength;
}

ui64 CGHeroInstance::getArmyStrength(int fortLevel) const
{
	if(!newHorizonsHeroes::hardLeadership::active(*this))
		return CCreatureSet::getArmyStrength(fortLevel);
	ui64 result = 0;
	for(const auto & [slot, count] : newHorizonsHeroes::fightingTroops(*this))
		result += strengthOf(getStack(slot), count, fortLevel);
	return result;
}

uint64_t CGHeroInstance::getArmyStrengthPerceivedByOthers() const
{
	uint64_t armyStrength = getArmyStrength();

	// artifacts such as Diplomat's Cloak make hero army look stronger or weaker than it is
	for(const auto bonusList = getBonusesOfType(BonusType::DIPLOMACY_ARMY_STRENGTH_MULTIPLIER); const auto & bonus : *bonusList)
		armyStrength = armyStrength * bonus->val / 100;

	return armyStrength;
}

bool CGHeroInstance::compareCampaignValue(const CGHeroInstance * left, const CGHeroInstance * right)
{
	// https://heroes.thelazy.net/index.php/Power_rating

	uint32_t leftLevel = left->level;
	uint64_t leftExperience = left->exp;
	uint32_t leftPrimary = left->getPrimSkillLevel(PrimarySkill::ATTACK) + left->getPrimSkillLevel(PrimarySkill::DEFENSE) + left->getPrimSkillLevel(PrimarySkill::SPELL_POWER) + left->getPrimSkillLevel(PrimarySkill::DEFENSE);
	uint32_t leftPrimaryAndLevel = leftPrimary + leftLevel;

	uint32_t rightLevel = right->level;
	uint64_t rightExperience = right->exp;
	uint32_t rightPrimary = right->getPrimSkillLevel(PrimarySkill::ATTACK) + right->getPrimSkillLevel(PrimarySkill::DEFENSE) + right->getPrimSkillLevel(PrimarySkill::SPELL_POWER) + right->getPrimSkillLevel(PrimarySkill::DEFENSE);
	uint32_t rightPrimaryAndLevel = rightPrimary + rightLevel;

	if (leftPrimaryAndLevel != rightPrimaryAndLevel)
		return leftPrimaryAndLevel > rightPrimaryAndLevel;

	if (leftLevel != rightLevel)
		return leftLevel > rightLevel;

	if (leftExperience != rightExperience)
		return leftExperience > rightExperience;

	return left->getHeroTypeID() > right->getHeroTypeID();
}

ui64 CGHeroInstance::getTotalStrength() const
{
	double ret = getHeroStrength() * getArmyStrength();
	return static_cast<ui64>(ret);
}

TExpType CGHeroInstance::calculateXp(TExpType exp) const
{
	return calculateXp(exp, 0);
}

TExpType CGHeroInstance::calculateXp(TExpType exp, int32_t additionalPercent) const
{
	return newHorizonsHeroes::calculateLearningSpecialtyExperience(*this, exp, additionalPercent);
}

int32_t CGHeroInstance::getCasterUnitId() const
{
	return id.getNum();
}

int32_t CGHeroInstance::getSpellSchoolLevel(const spells::Spell * spell, SpellSchool * outSelectedSchool) const
{
	int32_t skill = -1; //skill level

	for(const auto & cnf : getSpellSchools(spell))
	{
		int32_t thisSchool = magicSchoolMastery.getMastery(cnf); //FIXME: Bonus shouldn't be additive (Witchking Artifacts : Crown of Skies)
		if(thisSchool > skill)
		{
			skill = thisSchool;
			if(outSelectedSchool)
				*outSelectedSchool = cnf;
		}
	}

	vstd::amax(skill, magicSchoolMastery.getMastery(SpellSchool::ANY)); //any school bonus
	vstd::amax(skill, valOfBonuses(BonusType::SPELL, BonusSubtypeID(spell->getId()))); //given by artifact or other effect

	vstd::amax(skill, 0); //in case we don't know any school
	vstd::amin(skill, 3);
	return skill;
}

namespace
{
/// The increases of a hero's spells in the order in which getSpellBonus applies them, in percent.
std::array<int32_t, 4> spellBonusStages(const CGHeroInstance & hero, const spells::Spell & spell, const battle::Unit * affectedStack)
{
	std::array<int32_t, 4> result{};
	//applying sorcery secondary skill
	if(spell.isMagical())
		result[0] = hero.valOfBonuses(BonusType::SPELL_DAMAGE, BonusSubtypeID(SpellSchool::ANY)) - 100;

	result[1] = hero.valOfBonuses(BonusType::SPECIFIC_SPELL_DAMAGE, BonusSubtypeID(spell.getId()));

	auto damageSchools = hero.getSpellSchools(&spell);
	// Existing elemental artifacts retain their legacy affinity; new school
	// bonuses can also apply, without stacking the two school multipliers.
	spell.forEachSchool([&](const SpellSchool & school, bool & stop)
	{
		if(!vstd::contains(damageSchools, school))
			damageSchools.push_back(school);
	});
	for(const auto & cnf : damageSchools)
		vstd::amax(result[2], hero.valOfBonuses(BonusType::SPELL_DAMAGE, BonusSubtypeID(cnf)));

	if(affectedStack) //Hero specials like Solmyr, Deemer
	{
		const int targetLevel = affectedStack->creatureLevel();
		const int assumedLevel = std::max(targetLevel, 1);

		// legacy: value is pre-multiplied by hero level (TIMES_HERO_LEVEL), so rounding is multiply-first; kept unchanged for compatibility
		result[3] += hero.valOfBonuses(BonusType::SPECIAL_SPELL_LEV, BonusSubtypeID(spell.getId())) / assumedLevel;

		// scaling specialty: raw percent per step with H3-correct divide-first rounding; treat level-0 units (war machines) as level 1
		result[3] += hero.valOfBonuses(BonusType::SPECIAL_SPELL_SCALING, BonusSubtypeID(spell.getId())) * (hero.level / assumedLevel);
	}
	return result;
}
}

int64_t CGHeroInstance::getSpellBonus(const spells::Spell * spell, int64_t base, const battle::Unit * affectedStack) const
{
	for(const int32_t percent : spellBonusStages(*this, *spell, affectedStack))
		if(percent != 0)
			base = static_cast<int64_t>(base * static_cast<double>(100 + percent) / 100.0);
	return base;
}

int32_t CGHeroInstance::getSpellBonusPercent(const spells::Spell * spell, const battle::Unit * affectedStack) const
{
	const auto stages = spellBonusStages(*this, *spell, affectedStack);
	return std::accumulate(stages.begin(), stages.end(), 0);
}

int32_t CGHeroInstance::getElementalSpellDamageBonus(SpellDamageElement element) const
{
	// A row without an element counts for every damaging spell.
	const int32_t everySpell = valOfBonuses(BonusType::ELEMENTAL_SPELL_DAMAGE, BonusSubtypeID());
	if(element == SpellDamageElement::NONE)
		return everySpell;
	const BonusSubtypeID subtype(BonusCustomSubtype(static_cast<int32_t>(element)));
	return everySpell + newHorizonsItemLimits::elementDamage(*this, subtype);
}

int64_t CGHeroInstance::getSpecificSpellBonus(const spells::Spell * spell, int64_t base) const
{
	base = static_cast<int64_t>(base * (100 + valOfBonuses(BonusType::SPECIFIC_SPELL_DAMAGE, BonusSubtypeID(spell->getId()))) / 100.0);
	return base;
}

int32_t CGHeroInstance::getEffectLevel(const spells::Spell * spell) const
{
	return getSpellSchoolLevel(spell);
}

int32_t CGHeroInstance::getEffectPower(const spells::Spell * spell) const
{
	const int32_t own = getPrimSkillLevel(PrimarySkill::SPELL_POWER);
	return spell ? itemSpellRules::spellPowerRating(*this, *spell, own) : heroAttributes::rating(*this, own);
}

int32_t CGHeroInstance::getEffectPowerDivisor(const spells::Spell * spell) const
{
	return usesPrimaryGrowth()
		? heroAttributes::RATING_PER_POINT * compiledDevelopment()->powerDivisor() / heroAttributes::POWER_STEPS_PER_POINT : 1;
}

int32_t CGHeroInstance::getEnchantPower(const spells::Spell * spell) const
{
	int32_t spellpower = std::max(1, getEffectPower(spell) / getEffectPowerDivisor(spell));
	int32_t durationCommon = valOfBonuses(BonusType::SPELL_DURATION, BonusSubtypeID());
	int32_t durationSpecific = valOfBonuses(BonusType::SPELL_DURATION, BonusSubtypeID(spell->getId()));

	return spellpower + durationCommon + durationSpecific;
}

int64_t CGHeroInstance::getEffectValue(const spells::Spell * spell) const
{
	return 0;
}

int64_t CGHeroInstance::getEffectRange(const spells::Spell * spell) const
{
	return 0;
}

PlayerColor CGHeroInstance::getCasterOwner() const
{
	return tempOwner;
}

std::string CGHeroInstance::getCasterNameTextID() const
{
	return getNameTextID();
}

void CGHeroInstance::getCastDescription(const spells::Spell * spell, const battle::Units & attacked, MetaString & text) const
{
	const bool singleTarget = attacked.size() == 1;
	const int textIndex = singleTarget ? 195 : 196;

	text.appendLocalString(EMetaText::GENERAL_TXT, textIndex);
	text.replaceTextID(getCasterNameTextID());
	text.replaceName(spell->getId());
	if(singleTarget)
		attacked.at(0)->addNameReplacement(text, 2);
}

const CGHeroInstance * CGHeroInstance::getHeroCaster() const
{
	return this;
}

void CGHeroInstance::spendMana(ServerCallback * server, const int spellCost) const
{
	if(spellCost != 0)
	{
		SetMana change;
		change.hid = id;
		if(spellCost > 0)
			change.setOperation(SetMana::Operation::SPEND, spellCost);
		else
			change.setOperation(SetMana::Operation::RESTORE_NORMAL, -static_cast<int64_t>(spellCost));
		server->apply(change);
	}
}

bool CGHeroInstance::canLearnSpell(const spells::Spell * spell, bool allowBanned) const
{
	return canLearnSpellImpl(spell, allowBanned, false, true, false);
}

void CGHeroInstance::validateNewHorizonsSageSerialization() const
{
	if(!id.hasValue() && !newHorizonsSageGuildVisits.empty())
		throw std::runtime_error("New Horizons Sage visits require a valid hero identity");
	for(const auto town : newHorizonsSageGuildVisits)
		if(!town.hasValue() || town == id)
			throw std::runtime_error("Invalid New Horizons Sage Guild visit state");
}

void CGHeroInstance::markNewHorizonsSageGuildVisit(ObjectInstanceID town)
{
	validateNewHorizonsSageSerialization();
	if(!town.hasValue() || town == id || newHorizonsSageGuildVisits.contains(town))
		throw std::runtime_error("Invalid or repeated New Horizons Sage Guild visit");
	newHorizonsSageGuildVisits.insert(town);
}

bool CGHeroInstance::canUseNewHorizonsLegendaryReputation(int32_t month) const
{
	return id.hasValue() && month >= 1 && newHorizonsLegendaryReputationLastMonth < month
		&& hasActivePerk(newHorizonsDiplomacy::SKILL_ID, newHorizonsDiplomacy::LEGENDARY_REPUTATION_ID);
}

void CGHeroInstance::validateNewHorizonsLegendaryReputationSerialization(int32_t currentMonth) const
{
	if(newHorizonsLegendaryReputationLastMonth < -1 || newHorizonsLegendaryReputationLastMonth == 0
		|| (newHorizonsLegendaryReputationLastMonth > 0 && !id.hasValue()))
		throw std::runtime_error("Invalid New Horizons Legendary Reputation month");
	if(currentMonth >= 1 && newHorizonsLegendaryReputationLastMonth > currentMonth)
		throw std::runtime_error("New Horizons Legendary Reputation month is in the future");
}

void CGHeroInstance::markNewHorizonsLegendaryReputationUsed(int32_t month)
{
	validateNewHorizonsLegendaryReputationSerialization();
	if(!canUseNewHorizonsLegendaryReputation(month))
		throw std::runtime_error("Invalid or repeated New Horizons Legendary Reputation use");
	newHorizonsLegendaryReputationLastMonth = month;
}

void CGHeroInstance::validateNewHorizonsRecruitersContactsSerialization() const
{
	if(newHorizonsRecruitersContactsLastWeek < -1 || (newHorizonsRecruitersContactsLastWeek >= 0 && !id.hasValue()))
		throw std::runtime_error("Invalid New Horizons Recruiter's Contacts week");
}

void CGHeroInstance::markNewHorizonsRecruitersContactsUsed(int32_t week)
{
	validateNewHorizonsRecruitersContactsSerialization();
	if(week < 0 || week <= newHorizonsRecruitersContactsLastWeek)
		throw std::runtime_error("Invalid or repeated New Horizons Recruiter's Contacts use");
	newHorizonsRecruitersContactsLastWeek = week;
}

bool CGHeroInstance::canLearnSpellFromAcquiredScroll(SpellID) const
{
	return false; // Archivist is retired. Scroll casting access is unchanged.
}

bool CGHeroInstance::canLearnAdventureSpellFromGuild(const spells::Spell * spell, const CGTownInstance * town) const
{
	if(!spell || !town || town->getOwner() != getOwner() || town->getVisitingHero() != this)
		return false;
	const auto guildLevel = newHorizonsMagic::adventureSpellGuildLevel(getMagicRules(), spell->getId());
	if(!guildLevel || town->mageGuildLevel() < *guildLevel
		|| !town->hasNewHorizonsAdventureSpellUnlocked(*guildLevel))
		return false;
	return canLearnSpellImpl(spell, false, false, true, true);
}

CGHeroInstance::SpellLearningStatus CGHeroInstance::getSpellLearningStatus(const spells::Spell * spell, bool allowBanned) const
{
	if(canLearnSpell(spell, allowBanned))
		return SpellLearningStatus::LEARNABLE;

	if(!spell || !newHorizonsMagic::rulesActive(getMagicRules())
		|| newHorizonsMagic::hasSchoolProficiency(this, spell->getId()))
		return SpellLearningStatus::UNAVAILABLE;

	if(canLearnSpellImpl(spell, allowBanned, true, false, false))
		return SpellLearningStatus::INSUFFICIENT_SCHOOL;

	return SpellLearningStatus::UNAVAILABLE;
}

bool CGHeroInstance::canLearnSpellImpl(const spells::Spell * spell, bool allowBanned,
	bool ignoreSchoolProficiency, bool logWarnings, bool allowAdventureGuildUnlock) const
{
	if(!spell || !newHorizonsMagic::spellAllowedByHeroRoster(getMagicRules(), spell->getId()))
		return false;
	if(spell->isCommonHeroSpell()
		&& !allowAdventureGuildUnlock
		&& !newHorizonsMagic::spellAvailableForOrdinaryAcquisition(getMagicRules(), spell->getId()))
		return false;
	if(isNewHorizonsSpellExcluded(spell->getId()))
		return false;
	if(!hasSpellbook())
		return false;

	if(newHorizonsMagic::rulesActive(getMagicRules()))
	{
		if(!ignoreSchoolProficiency && !newHorizonsMagic::hasSchoolProficiency(this, spell->getId()))
			return false;
	}
	else if(getSpellLevel(spell) > maxSpellLevel()) // legacy Wisdom gate
		return false;

	if(vstd::contains(spells, spell->getId()))//already known
		return false;

	if(spell->isSpecial())
	{
		if(logWarnings)
			logGlobal->warn("Hero %s try to learn special spell %s", nodeName(), spell->getNameTextID());
		return false;//special spells can not be learned
	}

	if(spell->isCreatureAbility())
	{
		if(logWarnings)
			logGlobal->warn("Hero %s try to learn creature spell %s", nodeName(), spell->getNameTextID());
		return false;//creature abilities can not be learned
	}

	if(!allowBanned && !cb->isAllowed(spell->getId()))
	{
		if(logWarnings)
			logGlobal->warn("Hero %s try to learn banned spell %s", nodeName(), spell->getNameTextID());
		return false;//banned spells should not be learned
	}

	return true;
}

/**
 * Calculates what creatures and how many to be raised from a battle.
 * @param battleResult The results of the battle.
 * @return Returns a pair with the first value indicating the ID of the creature
 * type and second value the amount. Both values are returned as -1 if necromancy
 * could not be applied.
 */
CStackBasicDescriptor CGHeroInstance::calculateNecromancy (const BattleResult &battleResult) const
{
	TConstBonusListPtr improvedNecromancy = getBonusesOfType(BonusType::IMPROVED_NECROMANCY);

	// need skill or cloak of undead king - lesser artifacts don't work without skill
	if (improvedNecromancy->empty())
		return CStackBasicDescriptor();

	bool hasRaisedUnitsBonus = hasBonusOfType(BonusType::UNDEAD_RAISE_PERCENTAGE);
	int raisedUnitsPercentage = std::clamp(valOfBonuses(BonusType::UNDEAD_RAISE_PERCENTAGE), 0, 100);
	if(raisedUnitsPercentage == 0 && !hasRaisedUnitsBonus)
		return CStackBasicDescriptor();

	const std::map<CreatureID,si32> &casualties = battleResult.casualties[CBattleInfoEssentials::otherSide(battleResult.winner)];
	if(casualties.empty())
		return CStackBasicDescriptor();

	// figure out what to raise - pick strongest creature meeting requirements
	CreatureID bestCreature = CreatureID::NONE;
	int necromancerPower = improvedNecromancy->totalValue();

	// pick best bonus available
	for(const std::shared_ptr<Bonus> & newPick : *improvedNecromancy)
	{
		// addInfo[0] = required necromancy skill
		// MOD COMPATIBILITY: older saves stored multi-element legacy addInfo
		// as std::vector<int32_t> regardless of bonus type; saves taken with that bug
		// keep the wrong variant after re-save. Fall back to the first vector element.
		int requiredSkill = 0;
		if(newPick->parameters)
		{
			try
			{
				requiredSkill = newPick->parameters->toNumber();
			}
			catch(const std::runtime_error &)
			{
				const auto & vec = newPick->parameters->toVector();
				if(!vec.empty())
					requiredSkill = vec.front();
			}
		}
		if(newPick->parameters && requiredSkill > necromancerPower)
			continue;

		CreatureID newCreature = newPick->subtype.as<CreatureID>();;

		if(!bestCreature.hasValue())
		{
			bestCreature = newCreature;
		}
		else
		{
			auto quality = [](CreatureID pick) -> std::tuple<int, int>
			{
				const auto * c = pick.toCreature();
				return std::tuple<int, int> {c->getLevel(), static_cast<int>(c->getFullRecruitCost().marketValue())};
			};
			if(quality(bestCreature) < quality(newCreature))
				bestCreature = newCreature;
		}
	}

	assert(bestCreature != CreatureID::NONE);
	CreatureID selectedCreature = bestCreature;

	// raise upgraded creature (at 2/3 rate) if no space available otherwise
	if(getSlotFor(selectedCreature) == SlotID())
	{
		for (const auto & slot : Slots())
		{
			if (selectedCreature.toCreature()->isMyDirectOrIndirectUpgrade(slot.second->getCreature()))
			{
				selectedCreature = slot.second->getCreatureID();
				break;
			}
		}
	}

	// calculate number of creatures raised - killed units contribute proportionally to their health, up to health of raised creature
	const double raisedUnitHealth = selectedCreature.toCreature()->getMaxHealth();
	double raisedUnits = 0;
	for(const auto & casualty : casualties)
	{
		const CCreature * c = casualty.first.toCreature();
		double raisedFromCasualty = std::min(c->getMaxHealth() / raisedUnitHealth, 1.0) * casualty.second * raisedUnitsPercentage;

		if (bestCreature != selectedCreature)
			raisedUnits += raisedFromCasualty * 2 / 3 / 100;
		else
			raisedUnits += raisedFromCasualty / 100;
	}

	return CStackBasicDescriptor(selectedCreature, std::max(static_cast<int>(raisedUnits), 1));
}

bool CGHeroInstance::mayPassNeutralArmies() const
{
	return hasActivePerk("new-horizons:diplomacy", "new-horizons:diplomacy.peacemaker")
		|| newHorizonsItemDay::mapEffect(*this, BonusType::PASSES_NEUTRAL_ARMY) > 0;
}

bool CGHeroInstance::hasSpentPassage(int32_t week) const
{
	if(!hasUsedNewHorizonsPeacemaker(week))
		return false;
	static const CSelector spentToday = Selector::type()(BonusType::PASSES_NEUTRAL_ARMY).And(Selector::sourceTypeSel(BonusSource::OTHER));
	return newHorizonsItemDay::mapEffect(*this, BonusType::PASSES_NEUTRAL_ARMY) < 2 || hasBonus(spentToday);
}

int CGHeroInstance::getSightRadius() const
{
	int baseValue = LIBRARY->engineSettings()->getInteger(EGameSettings::HEROES_BASE_SCOUNTING_RANGE);
	int radius = applyBonuses(BonusType::SIGHT_RADIUS, baseValue);
	const TConstBonusListPtr bonuses = getBonusesOfType(BonusType::SIGHT_RADIUS);
	const auto idle = [this](const auto & bonus)
	{
		return bonus->source == BonusSource::ARTIFACT
			&& newHorizonsItemDay::beginsTomorrow(*this, bonus->sid.template as<ArtifactID>());
	};
	if(std::ranges::any_of(*bonuses, idle))
	{
		BonusList counting;
		for(const auto & bonus : *bonuses)
			if(!idle(bonus))
				counting.push_back(bonus);
		radius = counting.totalValue(baseValue);
	}
	const int scouting = hasActivePerk("new-horizons:logistics", "new-horizons:logistics.scouting") ? 5 : 0;
	return static_cast<int>(std::min<int64_t>(static_cast<int64_t>(radius) + scouting,
		std::numeric_limits<int>::max()));
}


// /**
//  * Places an artifact in hero's backpack. If it's a big artifact equips it
//  * or discards it if it cannot be equipped.
//  */
// void CGHeroInstance::giveArtifact (ui32 aid) //use only for fixed artifacts
// {
// 	CArtifact * const artifact = LIBRARY->arth->objects[aid]; //pointer to constant object
// 	CArtifactInstance *ai = CArtifactInstance::createNewArtifactInstance(artifact);
// 	ai->putAt(this, ai->firstAvailableSlot(this));
// }

BoatId CGHeroInstance::getBoatType() const
{
	return BoatId(LIBRARY->townh->getById(getHeroClass()->faction)->getBoatType());
}

EPathfindingLayer CGHeroInstance::getBoatLayer() const
{
	return EPathfindingLayer::SAIL;
}

void CGHeroInstance::getOutOffsets(std::vector<int3> &offsets) const
{
	offsets = {
		{0, -1, 0},
		{+1, -1, 0},
		{+1, 0, 0},
		{+1, +1, 0},
		{0, +1, 0},
		{-1, +1, 0},
		{-1, 0, 0},
		{-1, -1, 0},
	};
}

const IObjectInterface * CGHeroInstance::getObject() const
{
	return this;
}

const JsonNode & CGHeroInstance::getMagicRules() const
{
	static const JsonNode legacy;
	if(battle)
		return battle->getMagicRules();
	return cb ? cb->getMagicRules() : legacy;
}

void CGHeroInstance::setProtectedAdventureFlightLayer(EPathfindingLayer layer)
{
	if(layer != EPathfindingLayer::LAND && layer != EPathfindingLayer::AIR)
		throw std::runtime_error("Invalid protected adventure flight layer");
	protectedAdventureFlightLayer = layer;
}

void CGHeroInstance::validateProtectedAdventureMobilitySerialization() const
{
	if(protectedAdventureFlightLayer != EPathfindingLayer::LAND && protectedAdventureFlightLayer != EPathfindingLayer::AIR)
		throw std::runtime_error("Invalid protected adventure flight layer");
	if(protectedAdventureFlightLayer == EPathfindingLayer::AIR && inBoat())
		throw std::runtime_error("A boat cannot carry an on-foot flight receipt");
}

std::pair<int32_t, int32_t> CGHeroInstance::getMoraleLimits() const
{
	if(const auto limits = newHorizonsMagic::moraleLimits(getMagicRules()))
		return *limits;
	return AFactionMember::getMoraleLimits();
}

TConstBonusListPtr CGHeroInstance::getMoraleBonuses() const
{
	return newHorizonsGlyphsOfFear::appendMoraleBonuses(
		newHorizonsDiscipline::espritDeCorpsMoraleBonuses(this, *this), this);
}

std::vector<SpellSchool> CGHeroInstance::getSpellSchools(const spells::Spell * spell) const
{
	return newHorizonsMagic::spellSchools(getMagicRules(), spell->getId());
}

int CGHeroInstance::getSpellLevel(const spells::Spell * spell) const
{
	return newHorizonsMagic::spellLevel(getMagicRules(), spell->getId());
}

int32_t CGHeroInstance::getListedSpellCost(const spells::Spell * sp) const
{
	return newHorizonsMagic::spellCost(getMagicRules(), sp->getId(), getSpellSchoolLevel(sp));
}

int32_t CGHeroInstance::getSpellCost(const spells::Spell * sp) const
{
	const int listedCost = getListedSpellCost(sp);
	if(newHorizonsMagic::isAdventureSpell(getMagicRules(), sp->getId()))
	{
		const auto & rules = getMagicRules();
		if(usesCurrentAdventureMovementArtifactRules(rules) && cb && cb->isAllowed(sp->getId())
			&& !isNewHorizonsSpellExcluded(sp->getId()))
		{
			const auto sources = getSourcesForSpell(sp->getId());
			if(sp->getId() == waterWalkSpellID()
				&& vstd::contains(sources, BonusSourceID(bootsOfLevitationArtifactID())))
				return newHorizonsMagic::listedAdventureCost(rules, bootsOfLevitationWaterWalkCost);
			if(sp->getId() == flySpellID()
				&& vstd::contains(sources, BonusSourceID(angelWingsArtifactID())))
				return newHorizonsMagic::listedAdventureCost(rules, angelWingsFlyCost);
		}
		return listedCost;
	}
	const int rank = newHorizonsMagic::wisdomRank(this);
	const int cost = rank == MasteryLevel::NONE ? listedCost
		: newHorizonsMagic::wisdomAdjustedCost(listedCost, 1, rank);
	return itemSpellRules::reducedCost(*this, *sp, newHorizonsHeroes::chosenSpecialtyAdjustedCost(cost,
		compiledDevelopment()->chosenManaDiscount(getHeroTypeID(), sp->getId())));
}

void CGHeroInstance::pushPrimSkill( PrimarySkill which, int val )
{
	auto sel = Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(which))
		.And(Selector::sourceType()(BonusSource::HERO_BASE_SKILL));

	removeBonuses(sel);
	addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::HERO_BASE_SKILL, val, BonusSourceID(id), BonusSubtypeID(which)));
}

EAlignment CGHeroInstance::getAlignment() const
{
	return getHeroClass()->getAlignment();
}

void CGHeroInstance::initExp(vstd::RNG & rand)
{
	exp = rand.nextInt(40, 89);
}

std::string CGHeroInstance::nodeName() const
{
	return "Hero " + getNameTextID();
}

std::optional<newHorizonsHeroes::DruidSpecialtyRules> CGHeroInstance::getDruidSpecialtyRules(
	newHorizonsHeroes::DruidSpecialtyKind specialty) const
{
	const auto rules = compiledDevelopment()->druid;
	if(!rules)
		return std::nullopt;
	const auto * heroType = getHeroType();
	if(!heroType)
		return std::nullopt;
	const char * identity = nullptr;
	switch(specialty)
	{
	case newHorizonsHeroes::DruidSpecialtyKind::HIGH_LORE: identity = "core:elleshar"; break;
	case newHorizonsHeroes::DruidSpecialtyKind::RESTORATIVE_SORCERESS: identity = "core:gem"; break;
	case newHorizonsHeroes::DruidSpecialtyKind::NATURAL_PHILOSOPHER: identity = "core:malcom"; break;
	}
	if(!identity || heroType->getJsonKey() != identity || newHorizonsHeroes::rampartSpecialtyRetiresHistorical(*this))
		return std::nullopt;
	return rules;
}

int64_t CGHeroInstance::getHighLoreManaBonus() const
{
	return getHighLoreManaBonus(getPrimSkillLevel(PrimarySkill::KNOWLEDGE));
}

int64_t CGHeroInstance::getHighLoreManaBonus(int projectedKnowledge) const
{
	const auto rules = getDruidSpecialtyRules(newHorizonsHeroes::DruidSpecialtyKind::HIGH_LORE);
	if(!rules || !newHorizonsMagic::spellPointRulesActive(getMagicRules())
		|| !perkState.hasSelection("new-horizons:wisdom", "new-horizons:wisdom.intelligence")
		|| !hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.intelligence"))
		return 0;
	const int64_t knowledge = std::max(0, heroAttributes::knowledgeMana(*this, projectedKnowledge));
	const auto ordinaryIntelligenceGain = std::max<int64_t>(0,
		knowledge * newHorizonsMagic::spellPointsIntelligenceMaximumPercent(getMagicRules()) / 100 - knowledge);
	return newHorizonsHeroes::druidSpecialtyExtra(ordinaryIntelligenceGain,
		newHorizonsHeroes::druidSpecialtyPercent(level, rules->highLore));
}

int CGHeroInstance::getArcanePreparationPercent() const
{
	const auto rules = compiledDevelopment()->arcanePreparation;
	const auto * heroType = getHeroType();
	if(!rules || !heroType || heroType->getJsonKey() != "core:serena"
		|| !newHorizonsMagic::spellPointRulesActive(getMagicRules()))
		return 0;
	return static_cast<int>(std::min<int64_t>(rules->maximumPercent,
		static_cast<int64_t>(rules->initialPercent) + static_cast<int64_t>(rules->percentPerLevel) * level));
}

int32_t CGHeroInstance::getArcanePreparationBufferBonus() const
{
	if(!compiledDevelopment()->arcanePreparation
		|| !getHeroType() || getHeroType()->getJsonKey() != "core:serena"
		|| !newHorizonsMagic::spellPointRulesActive(getMagicRules())
		|| !hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.intelligence"))
		return 0;
	const int64_t knowledge = std::max(0, heroAttributes::knowledgeMana(*this, getPrimSkillLevel(PrimarySkill::KNOWLEDGE)));
	const int64_t intelligence = std::max<int64_t>(0,
		knowledge * newHorizonsMagic::spellPointsIntelligenceMaximumPercent(getMagicRules()) / 100 - knowledge);
	if(intelligence == 0)
		return 0;
	return static_cast<int32_t>(std::min<int64_t>(std::numeric_limits<int32_t>::max(),
		std::max<int64_t>(1, intelligence * getArcanePreparationPercent() / 100)));
}

int64_t CGHeroInstance::getBottomlessMindManaBonus() const
{
	const auto rules = compiledDevelopment()->bottomlessMind;
	if(!rules)
		return 0;
	const auto * heroType = getHeroType();
	if(!heroType || heroType->getJsonKey() != "core:andra"
		|| !newHorizonsMagic::spellPointRulesActive(getMagicRules())
		|| !perkState.hasSelection("new-horizons:wisdom", "new-horizons:wisdom.intelligence")
		|| !hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.intelligence"))
		return 0;
	// ui32 level times the bounded coefficient fits int64_t. Saturate before
	// adding to existing capacity; neither this query nor manaLimit refills pools.
	return std::min<int64_t>(std::numeric_limits<int32_t>::max(),
		static_cast<int64_t>(level) * rules->pointsPerLevel);
}

int CGHeroInstance::getMasterSpellwardExtraBasisPoints(int ordinaryBasisPoints) const
{
	const auto rules = compiledDevelopment()->masterSpellward;
	if(!rules)
		return 0;
	const auto * heroType = getHeroType();
	if(!heroType || heroType->getJsonKey() != "core:thorgrim"
		|| !perkState.hasSelection("new-horizons:warcasting", "new-horizons:warcasting.spellward")
		|| !hasActivePerk("new-horizons:warcasting", "new-horizons:warcasting.spellward"))
		return 0;
	const int64_t ordinary = std::clamp(ordinaryBasisPoints, 0, 10000);
	const int64_t percent = std::min<int64_t>(rules->maximumExtraPercent,
		static_cast<int64_t>(level) * rules->percentPerLevel);
	// Keep fractional percentage points; the damage pipeline performs its own
	// final floor and aggregate cap. No bonus or RNG state is changed here.
	return static_cast<int>(std::min<int64_t>(10000 - ordinary, ordinary * percent / 100));
}

si32 CGHeroInstance::manaLimit() const
{
	return manaLimitForKnowledge(getPrimSkillLevel(PrimarySkill::KNOWLEDGE),
		newHorizonsMagic::spellPointRulesActive(getMagicRules()) ? 0 : manaPerKnowledgeCached.getValue());
}

si32 CGHeroInstance::manaLimitForKnowledge(int projectedKnowledge, int legacyPercentage) const
{
	const int ownMana = heroAttributes::knowledgeMana(*this, projectedKnowledge);
	if(ownMana <= 0)
		return 0; // No Skill, perk or specialty gives Mana to a hero without Knowledge.
	if(newHorizonsMagic::spellPointRulesActive(getMagicRules()))
	{
		const int64_t knowledge = ownMana;
		const bool intelligence = perkState.hasSelection("new-horizons:wisdom", "new-horizons:wisdom.intelligence")
			&& hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.intelligence");
		const int32_t percent = intelligence
			? newHorizonsMagic::spellPointsIntelligenceMaximumPercent(getMagicRules())
			: 100;
		const int64_t knowledgeCapacity = knowledge * percent / 100;
		return static_cast<si32>(std::min<int64_t>(
			knowledgeCapacity + getHighLoreManaBonus(projectedKnowledge) + getBottomlessMindManaBonus(), std::numeric_limits<si32>::max()));
	}

	// The cached percentage has a base of 1000%, ten Mana a point of Knowledge. The points of a
	// New Horizons hero already count so much here, so only the modifiers remain.
	const int percentageBase = usesPrimaryGrowth() ? 1000 : 100;
	const auto value = static_cast<int64_t>(ownMana) * legacyPercentage / percentageBase;
	return std::clamp<int64_t>(value, 0, std::numeric_limits<int32_t>::max());
}

int64_t CGHeroInstance::getManaAvailable() const
{
	return spellPointState.getTotal();
}

int32_t CGHeroInstance::getNormalSpellPoints() const
{
	return spellPointState.getNormal();
}

int32_t CGHeroInstance::getBufferSpellPoints() const
{
	return spellPointState.getBuffer();
}

void CGHeroInstance::initializeSpellPoints(int32_t normal, int32_t buffer)
{
	spellPointCapacityRevision.reset();
	if(normal < 0 || buffer < 0)
		throw std::runtime_error("Cannot initialize negative Spell Point pools");
	const int32_t maximum = newHorizonsMagic::spellPointRulesActive(getMagicRules())
		? manaLimit()
		: std::numeric_limits<int32_t>::max();
	if(!spellPointState.restoreSnapshot(normal, buffer, maximum))
		throw std::runtime_error("Cannot initialize invalid Spell Point pools");
	spellPointsInitialized = true;
}

void CGHeroInstance::restoreSpellPointSnapshot(int32_t normal, int32_t buffer)
{
	initializeSpellPoints(normal, buffer);
}

void CGHeroInstance::setNormalSpellPoints(int32_t value)
{
	if(value < 0)
		value = 0;
	const int32_t maximum = newHorizonsMagic::spellPointRulesActive(getMagicRules())
		? manaLimit()
		: std::numeric_limits<int32_t>::max();
	spellPointState.setNormal(value, maximum);
	spellPointsInitialized = true;
}

bool CGHeroInstance::restoreNormalSpellPoints(int32_t amount)
{
	const int32_t maximum = newHorizonsMagic::spellPointRulesActive(getMagicRules())
		? manaLimit()
		: std::numeric_limits<int32_t>::max();
	const bool restored = spellPointState.restoreNormal(amount, maximum);
	if(restored)
		spellPointsInitialized = true;
	return restored;
}

bool CGHeroInstance::grantBufferSpellPoints(int32_t amount)
{
	if(!newHorizonsMagic::spellPointRulesActive(getMagicRules()))
		return false;
	if(amount < 0)
		return false;
	if(const auto cap = newHorizonsHeroes::hoardedPowerCap(*this))
		amount = static_cast<int32_t>(std::min<int64_t>(amount, std::max<int64_t>(0, int64_t{*cap} - spellPointState.getBuffer())));
	const bool granted = spellPointState.grantBuffer(amount);
	if(granted)
		spellPointsInitialized = true;
	return granted;
}

bool CGHeroInstance::removeBufferSpellPoints(int64_t amount)
{
	const bool removed = spellPointState.removeBuffer(amount);
	if(removed)
		spellPointsInitialized = true;
	return removed;
}

bool CGHeroInstance::spendSpellPoints(int64_t amount)
{
	const bool spent = spellPointState.spend(amount);
	if(spent)
		spellPointsInitialized = true;
	return spent;
}

void CGHeroInstance::clampSpellPointsToCapacity()
{
	const auto revision = getTreeVersion();
	if(spellPointCapacityRevision && *spellPointCapacityRevision == revision)
		return;
	const int32_t maximum = newHorizonsMagic::spellPointRulesActive(getMagicRules())
		? manaLimit()
		: std::numeric_limits<int32_t>::max();
	spellPointState.clampNormal(maximum);
	spellPointCapacityRevision = revision;
}

HeroTypeID CGHeroInstance::getPortraitSource() const
{
	if (customPortraitSource.isValid())
		return customPortraitSource;
	else
		return getHeroTypeID();
}

int32_t CGHeroInstance::getIconIndex() const
{
	return getPortraitSource().toEntity(LIBRARY)->getIconIndex();
}

std::string CGHeroInstance::getClassNameTextID() const
{
	const auto * champion = getChampionClass();
	return champion ? champion->nameTextID : getBaseClassNameTextID();
}

std::string CGHeroInstance::getBaseClassNameTextID() const
{
	if (isCampaignGem())
		return "core.genrltxt.735";
	return getHeroClass()->getNameTextID();
}

std::string CGHeroInstance::getNameTextID() const
{
	if (!nameCustomTextId.empty())
		return nameCustomTextId;
	if (getHeroTypeID().hasValue())
		return getHeroType()->getNameTextID();

	// FIXME: called by logging from some specialties (mods?) before type is set on deserialization
	// assert(0);
	return "";
}

std::string CGHeroInstance::getBiographyTextID() const
{
	if (!biographyCustomTextId.empty())
		return biographyCustomTextId;
	if (getHeroTypeID().hasValue())
		return getHeroType()->getBiographyTextID();
	
	return ""; //for random hero
}

CGHeroInstance::ArtPlacementMap CGHeroInstance::putArtifact(const ArtifactPosition & pos, const CArtifactInstance * art)
{
	assert(art->canBePutAt(this, pos));

	if(ArtifactUtils::isSlotEquipment(pos))
		attachToSource(*art);
	auto placement = CArtifactSet::putArtifact(pos, art);
	if(ArtifactUtils::isSlotEquipment(pos))
		wornItemsChanged();
	return placement;
}

void CGHeroInstance::removeArtifact(const ArtifactPosition & pos)
{
	auto art = getArt(pos);
	assert(art);

	CArtifactSet::removeArtifact(pos);
	if(ArtifactUtils::isSlotEquipment(pos))
	{
		detachFromSource(*art);
		wornItemsChanged();
	}
}

bool CGHeroInstance::hasSpellbook() const
{
	return getArt(ArtifactPosition::SPELLBOOK);
}

void CGHeroInstance::addSpellToSpellbook(const SpellID & spell)
{
	spells.insert(spell);
}

void CGHeroInstance::removeSpellFromSpellbook(const SpellID & spell)
{
	spells.erase(spell);
}

bool CGHeroInstance::spellbookContainsSpell(const SpellID & spell) const
{
	return vstd::contains(spells, spell);
}

bool CGHeroInstance::isSpellInscribedForCasting(const SpellID & spellId) const
{
	if(!newHorizonsMagic::spellAllowedByHeroRoster(getMagicRules(), spellId))
		return false;

	if(hasSavedV3VariantDeclaration(getMagicRules(), spellId))
		return cb && cb->isAllowed(spellId) && !isNewHorizonsSpellExcluded(spellId)
			&& newHorizonsMagic::variantGrantAvailable(getMagicRules(), this, spellId);

	return spellbookContainsSpell(spellId) || isSpellbinderHatGrantEligible(spellId);
}

bool CGHeroInstance::isSpellbinderHatGrantEligible(const SpellID & spellId) const
{
	if(!newHorizonsMagic::spellAllowedByHeroRoster(getMagicRules(), spellId))
		return false;

	// The temporary grant is tied to this exact equipped artifact and a saved
	// New Horizons rules snapshot. Legacy games retain SPELLS_OF_LEVEL behavior.
	if(!spellId.hasValue() || !newHorizonsMagic::rulesActive(getMagicRules()) || !cb)
		return false;
	const auto * head = getArt(ArtifactPosition::HEAD);
	if(!head || head->getTypeId() != spellbindersHatArtifactID())
		return false;

	const auto * spell = spellId.toSpell();
	if(!spell || !spell->isCommonHeroSpell() || !spell->isCombat())
		return false;
	if(isNewHorizonsSpellExcluded(spellId) || !cb->isAllowed(spellId))
		return false;

	return getSpellLevel(spell) == 5;
}

std::set<SpellID> CGHeroInstance::getInscribedSpellsForCasting() const
{
	std::set<SpellID> result;
	for(const auto & spell : spells)
	{
		if(!newHorizonsMagic::spellAllowedByHeroRoster(getMagicRules(), spell))
			continue;

		if(!hasSavedV3VariantDeclaration(getMagicRules(), spell)
			|| isSpellInscribedForCasting(spell))
			result.insert(spell);
	}
	appendSavedVariantGrants(*this, result);

	if(!newHorizonsMagic::rulesActive(getMagicRules()) || !cb || !LIBRARY || !LIBRARY->spellh)
		return result;
	const auto * head = getArt(ArtifactPosition::HEAD);
	if(!head || head->getTypeId() != spellbindersHatArtifactID())
		return result;

	for(const auto & spell : LIBRARY->spellh->objects)
		if(spell && isSpellInscribedForCasting(spell->getId()))
			result.insert(spell->getId());

	return result;
}

std::vector<BonusSourceID> CGHeroInstance::getSourcesForSpell(const SpellID & spellId) const
{
	std::vector<BonusSourceID> sources;
	if(!newHorizonsMagic::spellAllowedByHeroRoster(getMagicRules(), spellId))
		return sources;
	if(isNewHorizonsSpellExcluded(spellId))
		return sources;
	if(hasSavedV3VariantDeclaration(getMagicRules(), spellId))
	{
		if(cb && cb->isAllowed(spellId) && newHorizonsMagic::variantGrantAvailable(getMagicRules(), this, spellId))
		{
			const auto * spell = spellId.toSpell();
			const auto & row = getMagicRules()["spells"][spell->getJsonKey()];
			const auto & skillIdentity = row["variant"]["skill"].String();
			const auto skillId = SecondarySkill::decode(skillIdentity);
			if(skillId >= 0)
				sources.emplace_back(SecondarySkill(skillId));
		}
		return sources;
	}

	if(hasSpellbook() && spellbookContainsSpell(spellId))
		sources.emplace_back(getArt(ArtifactPosition::SPELLBOOK)->getId());

	const auto & rules = getMagicRules();
	if(usesCurrentAdventureMovementArtifactRules(rules)
		&& newHorizonsMagic::isAdventureSpell(rules, spellId)
		&& cb && cb->isAllowed(spellId))
	{
		auto addArtifactGrantSource = [this, &sources](const BonusType type, const ArtifactID & artifact)
		{
			if(!hasArt(artifact, true, true))
				return;

			for(const auto bonusList = getBonusesOfType(type); const auto & bonus : *bonusList)
			{
				if(bonus->sid != BonusSourceID(artifact)
					|| !isNewHorizonsAdventureMovementArtifactBonus(*bonus))
					continue;

				if(!vstd::contains(sources, BonusSourceID(artifact)))
					sources.emplace_back(artifact);
				return;
			}
		};

		if(spellId == waterWalkSpellID())
			addArtifactGrantSource(BonusType::WATER_WALKING, bootsOfLevitationArtifactID());
		else if(spellId == flySpellID())
			addArtifactGrantSource(BonusType::FLYING_MOVEMENT, angelWingsArtifactID());
	}

	if(const auto grimoire = itemGrimoire::sourceOf(*this, spellId))
		sources.push_back(*grimoire);

	const BonusSourceID legacyScrollSource{ArtifactID(ArtifactID::SPELL_SCROLL)};
	for(const auto bonusList = getBonusesOfType(BonusType::SPELL, spellId); const auto & bonus : *bonusList)
	{
		if(bonus->source == BonusSource::ARTIFACT_INSTANCE && bonus->sid == legacyScrollSource)
		{
			// Scroll bonuses use the shared legacy artifact type as their source ID,
			// not the ID of the artifact instance that owns the bonus. Resolve that
			// marker to equipped matching scrolls so callers can retain provenance.
			for(const auto & slot : artifactsWorn)
			{
				const auto * artifact = slot.second.getArt();
				if(!artifact || !artifact->isScroll() || artifact->getScrollSpellID() != spellId)
					continue;

				const BonusSourceID instanceSource{artifact->getId()};
				if(!vstd::contains(sources, instanceSource))
					sources.emplace_back(instanceSource);
			}
		}
		else
		{
			sources.emplace_back(bonus->sid);
		}
	}

	bool tomesGrantBannedSpells = cb->getSettings().getBoolean(EGameSettings::SPELLS_TOMES_GRANT_BANNED_SPELLS);

	if (tomesGrantBannedSpells || cb->isAllowed(spellId))
	{
		const auto spell = spellId.toSpell();
		const auto tomeSchools = getSpellSchools(spell);
		for(const auto & cnf : tomeSchools)
		{
			for(const auto bonusList = getBonusesOfType(BonusType::SPELLS_OF_SCHOOL, cnf); const auto & bonus : *bonusList)
				sources.emplace_back(bonus->sid);
		}

		for(const auto bonusList = getBonusesOfType(BonusType::SPELLS_OF_LEVEL, BonusCustomSubtype::spellLevel(getSpellLevel(spell))); const auto & bonus : *bonusList)
		{
			// In New Horizons the Hat's temporary level-5 grant must not resurrect
			// map-banned or otherwise unavailable spells, even when legacy tome rules
			// allow other SPELLS_OF_LEVEL sources to grant banned spells.
			if(newHorizonsMagic::rulesActive(getMagicRules()) && isSpellbindersHatLevelGrant(*bonus)
				&& !isSpellbinderHatGrantEligible(spellId))
				continue;
			sources.emplace_back(bonus->sid);
		}
	}

	return sources;
}

bool CGHeroInstance::isNewHorizonsSpellExcluded(const SpellID & spell) const
{
	if(!newHorizonsMagic::rulesActive(getMagicRules()) || !getHeroType())
		return false;
	return vstd::contains(getHeroType()->excludedSpells, spell) && !newHorizonsHeroes::stormLordAllowsSpell(*this, spell)
		&& !newHorizonsHeroes::stonefallAllowsSpell(*this, spell);
}

void CGHeroInstance::removeSpellbook()
{
	spells.clear();

	if(hasSpellbook())
	{
		cb->gameState().getMap().removeArtifactInstance(*this, ArtifactPosition::SPELLBOOK);
	}
}

void CGHeroInstance::removeAllSpells()
{
	spells.clear();
}

std::set<SpellID> CGHeroInstance::getSpellsInSpellbook() const
{
	std::set<SpellID> result;
	for(const auto & spell : spells)
	{
		if(!hasSavedV3VariantDeclaration(getMagicRules(), spell))
			result.insert(spell);
		else if(isSpellInscribedForCasting(spell))
			result.insert(spell);
	}
	appendSavedVariantGrants(*this, result);

	return result;
}

int CGHeroInstance::maxSpellLevel() const
{
	return std::min(GameConstants::SPELL_LEVELS, valOfBonuses(BonusType::MAX_LEARNABLE_SPELL_LEVEL));
}

bool CGHeroInstance::inBoat() const
{
	return boardedBoat.hasValue();
}

const CGBoat * CGHeroInstance::getBoat() const
{
	if (boardedBoat.hasValue())
		return dynamic_cast<const CGBoat*>(cb->getObjInstance(boardedBoat));
	return nullptr;
}

CGBoat * CGHeroInstance::getBoat()
{
	if (boardedBoat.hasValue())
		return dynamic_cast<CGBoat*>(cb->gameState().getObjInstance(boardedBoat));
	return nullptr;
}

void CGHeroInstance::setBoat(CGBoat* newBoat)
{
	if (newBoat)
	{
		boardedBoat = newBoat->id;
		attachTo(*newBoat);
		newBoat->setBoardedHero(this);
	}
	else if (boardedBoat.hasValue())
	{
		auto oldBoat = getBoat();
		boardedBoat = {};
		detachFrom(*oldBoat);
		oldBoat->setBoardedHero(nullptr);
	}
}

void CGHeroInstance::restoreBonusSystem(CGameState & gs)
{
	CArmedInstance::restoreBonusSystem(gs);
	artDeserializationFix(gs, this);
	if (commander)
		commander->artDeserializationFix(gs, this->commander.get());
	if (boardedBoat.hasValue())
	{
		auto boat = gs.getObjInstance(boardedBoat);
		if (boat)
			attachTo(dynamic_cast<CGBoat&>(*boat));
	}
}

CBonusSystemNode & CGHeroInstance::whereShouldBeAttached(CGameState & gs)
{
	if(visitedTown.hasValue())
	{
		auto town = gs.getTown(visitedTown);
		return town->townAndVis;
	}
	else
		return CArmedInstance::whereShouldBeAttached(gs);
}

int CGHeroInstance::movementPointsAfterEmbark(int MPsBefore, int basicCost, bool disembark, const TurnInfo * ti,
	bool projectedLighthouse) const
{
	if(!ti->hasFreeShipBoarding() && !ti->hasNewHorizonsNavigation()
		&& !ti->hasNewHorizonsRapidEmbarkation())
		return 0; // take all MPs by default
	
	auto boatLayer = inBoat() ? getBoat()->layer : EPathfindingLayer::SAIL;

	if(boatLayer == EPathfindingLayer::AVIATE)
		return 0; // boarding an airship takes all MPs, can be extended to support airship boarding bonuses (similar to hasFreeShipBoarding)

	int mp1 = ti->getMaxMovePoints(disembark ? EPathfindingLayer::LAND : boatLayer);
	int mp2 = ti->getMaxMovePoints(disembark ? boatLayer : EPathfindingLayer::LAND);
	if(projectedLighthouse && boatLayer == EPathfindingLayer::SAIL)
	{
		if(disembark)
			mp2 = ti->getLighthouseSeaMovePoints();
		else
			mp1 = ti->getLighthouseSeaMovePoints();
	}
	if(ti->hasNewHorizonsRapidEmbarkation() && !ti->hasFreeShipBoarding())
	{
		// The perk specifies a final cost. Navigation does not halve it again;
		// free boarding retains its stronger ordinary-step-only exception.
		const int remaining = std::max(0, MPsBefore - newHorizonsMovement::rapidEmbarkationCost(mp2));
		return mp2 > 0 ? static_cast<int>(std::min<int64_t>(
			static_cast<int64_t>(remaining) * mp1 / mp2, std::numeric_limits<int>::max())) : 0;
	}
	if(ti->hasNewHorizonsNavigation())
	{
		// The shared step-cost helper already discounted basicCost. Without
		// free boarding, halve the usual all-remaining-movement charge instead.
		const int remaining = ti->hasFreeShipBoarding()
			? std::max(0, MPsBefore - basicCost) : std::max(0, MPsBefore) / 2;
		return mp2 > 0 ? static_cast<int>(std::min<int64_t>(
			static_cast<int64_t>(remaining) * mp1 / mp2, std::numeric_limits<int>::max())) : 0;
	}
	int ret = static_cast<int>((MPsBefore - basicCost) * static_cast<double>(mp1) / mp2);
	return ret;
}

EDiggingStatus CGHeroInstance::diggingStatus() const
{
	if(static_cast<int>(movement) < movementPointsLimit())
		return EDiggingStatus::LACK_OF_MOVEMENT;
	if(!ArtifactID(ArtifactID::GRAIL).toArtifact()->canBePutAt(this))
		return EDiggingStatus::BACKPACK_IS_FULL;
	return cb->getTileDigStatus(visitablePos());
}

ArtBearer CGHeroInstance::bearerType() const
{
	return ArtBearer::HERO;
}

void CGHeroInstance::setExperience(si64 value, ChangeValueMode mode)
{
	if(mode == ChangeValueMode::ABSOLUTE)
	{
		exp = value;
	}
	else
	{
		exp += value;
	}
}

bool CGHeroInstance::gainsLevel() const
{
	return level < LIBRARY->heroh->maxSupportedLevel() && exp >= static_cast<TExpType>(LIBRARY->heroh->reqExp(level+1));
}

newHorizonsHeroes::PerkState::OfferWeightContext CGHeroInstance::getPerkOfferWeightContext() const
{
	using Mode = newHorizonsHeroes::PerkState::OfferWeightMode;
	const auto owner = primaryGrowthRules.owner();
	const auto * compiled = owner ? owner->development().get() : nullptr;
	if(!compiled || !compiled->usesSkillOfferWeights())
		return {Mode::IntentionalLegacyNoCapturedTable, {}};
	return {Mode::CapturedTable, [owner](const std::string & skill) -> std::optional<int>
	{
		return owner->development()->skillOfferWeight(skill);
	}, compiled->offerWeights()};
}

bool CGHeroInstance::usesNewHorizonsNecromancy() const
{
	return getNewHorizonsNecromancyRank() > 0;
}

int CGHeroInstance::getNewHorizonsNecromancyRank() const
{
	const auto skill = SecondarySkill::decode("new-horizons:necromancy");
	if(skill < 0 || !compiledDevelopment()->active())
		return 0;
	if(!compiledDevelopment()->isFactionSkillForFaction(getFactionID(), SecondarySkill(skill)))
		return 0;
	return std::clamp<int>(getSecSkillLevel(SecondarySkill(skill)), 0, 3);
}

int32_t CGHeroInstance::getNewHorizonsNecromancyAmplifierBonusPercent() const
{
	if(newHorizonsNecromancy::raisingRank(*this) == 0)
		return 0;

	int32_t result = 0;
	const auto bonuses = getUnstackedBonuses(Selector::type()(BonusType::UNDEAD_RAISE_PERCENTAGE));
	for(const auto & bonus : *bonuses)
	{
		if(bonus->source != BonusSource::TOWN_STRUCTURE
			|| bonus->stacking != newHorizonsNecromancy::AMPLIFIER_STACKING_KEY
			|| bonus->val <= 0)
			continue;

		result = std::max(result, bonus->val);
	}
	return result > 0 && cb ? result + newHorizonsGovernors::amplifierAttunementPoints(*cb, getOwner()) : result;
}

void CGHeroInstance::applyPerkSelection(const newHorizonsHeroes::PerkSelection & selection)
{
	perkState.select(selection.skillId, selection.perkId, getPerkSkillRank(selection.skillId));
	const bool dataPerkEffects = preparedPilotPerks && preparedPilotPerks->hasPerkEffects(selection.perkId);
	if(selection.skillId == "new-horizons:luck" || dataPerkEffects)
	{
		const int skillIndex = SecondarySkill::decode(selection.skillId);
		if(skillIndex >= 0)
			updateSkillBonus(SecondarySkill(skillIndex), getPerkSkillRank(selection.skillId));
	}
	if(selection.perkId == newHorizonsTraining::LOYAL_MERCENARIES)
		armyChanged();
	// Perks can affect derived capacity without adding a bonus node.
	spellPointCapacityRevision.reset();
}

std::optional<newHorizonsHeroes::MasteryView> CGHeroInstance::getMasteryView() const
{
	if(!newHorizonsHeroes::usesRules(masteryState.rules))
		return std::nullopt;
	newHorizonsHeroes::MasteryView view;
	view.pending = masteryState.pending;
	for(const auto & selection : masteryState.selected)
		view.choices.push_back({selection, getSecSkillLevel(selection.skill) == MasteryLevel::EXPERT});
	for(const SecondarySkill skill : {SecondarySkill(SecondarySkill::ARTILLERY), SecondarySkill(SecondarySkill::LOGISTICS)})
	{
		if(!masteryState.rules.masteryOptions(skill)
			|| masteryState.hasChoice(skill) || getSecSkillLevel(skill) != MasteryLevel::EXPERT)
			continue;
		const bool eligible = skill == SecondarySkill::ARTILLERY ? masteryState.artilleryEligible : masteryState.logisticsEligible;
		if(eligible && masteryState.eligibilityLevel == static_cast<uint32_t>(openedLevel()))
			view.awaitingChoice.push_back(skill);
		else
			view.eligibleNextLevel.push_back(skill);
	}
	return view;
}

void CGHeroInstance::captureMasteryEligibility(uint32_t nextLevel)
{
	captureMasteryEligibility(nextLevel, getSecSkillLevel(SecondarySkill::ARTILLERY) == MasteryLevel::EXPERT,
		getSecSkillLevel(SecondarySkill::LOGISTICS) == MasteryLevel::EXPERT);
}

void CGHeroInstance::captureMasteryEligibility(uint32_t nextLevel, bool artilleryExpertBeforeGain, bool logisticsExpertBeforeGain)
{
	masteryState.captureBeforeLevel(nextLevel,
		artilleryExpertBeforeGain ? MasteryLevel::EXPERT : MasteryLevel::NONE,
		logisticsExpertBeforeGain ? MasteryLevel::EXPERT : MasteryLevel::NONE);
}

std::optional<newHorizonsHeroes::MasteryOffer> CGHeroInstance::prepareMasteryOffer() const
{
	return masteryState.prepareOffer(id, getOwner(), static_cast<uint32_t>(openedLevel()));
}

void CGHeroInstance::applyMasteryOffer(const newHorizonsHeroes::MasteryOffer & offer)
{
	if(offer.hero != id || offer.player != getOwner() || offer.level != static_cast<uint32_t>(openedLevel())
		|| getSecSkillLevel(offer.skill) != MasteryLevel::EXPERT)
		throw std::runtime_error("Mastery offer does not belong to current Expert hero");
	masteryState.applyOffer(offer);
}

void CGHeroInstance::applyMasteryChoice(uint64_t sequence, int choice)
{
	const int rank = masteryState.pending ? getSecSkillLevel(masteryState.pending->skill) : MasteryLevel::NONE;
	const auto error = masteryState.accept(id, getOwner(), sequence, static_cast<uint32_t>(openedLevel()), rank, choice);
	if(error != newHorizonsHeroes::MasteryReplyError::NONE)
		throw std::runtime_error("Invalid authoritative mastery choice");
	refreshMasteryBonuses();
}

void CGHeroInstance::refreshMasteryBonuses()
{
	removeBonuses(Selector::sourceType()(BonusSource::HERO_MASTERY));
	for(const auto & selection : masteryState.selected)
		if(getSecSkillLevel(selection.skill) == MasteryLevel::EXPERT)
			for(const auto & bonus : newHorizonsHeroes::masteryBonuses(selection.option))
				addNewBonus(bonus);
}

void CGHeroInstance::levelUp(const std::array<int, GameConstants::PRIMARY_SKILLS> & gains)
{
	lastPrimaryGains = gains;
	++level;
	refreshCreatureLineSpecialtyBonuses(newHorizonsConfluxCombat::passiveBonusesScale(*this));
	newHorizonsHeroes::refreshLevelScaledSpecialtyBonus(*this);
	newHorizonsHeroes::learnStormLordSpells(*this);
	newHorizonsHeroes::learnStonefallSpells(*this);
	refreshFortuneChildSpecialtyBonus();
	//update specialty and other bonuses that scale with level
	nodeHasChanged();
}


int CGHeroInstance::getFortuneChildLuckBonus() const
{
	const auto rules = compiledDevelopment()->fortuneChild;
	const auto * heroType = getHeroType();
	if(!rules || !heroType || heroType->getJsonKey() != "core:daremyth")
		return 0;
	const std::string marker = "new-horizons:fortune-child:" + std::to_string(heroType->getId().getNum());
	if(std::ranges::none_of(getExportedBonusList(), [&marker](const auto & bonus)
		{ return bonus && bonus->type == BonusType::LUCK && bonus->stacking == marker; }))
		return 0;
	return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(),
		static_cast<int64_t>(level) / rules->levelStep * rules->luckPerStep));
}

void CGHeroInstance::refreshFortuneChildSpecialtyBonus()
{
	const auto * heroType = getHeroType();
	if(!heroType || heroType->getJsonKey() != "core:daremyth"
		|| !compiledDevelopment()->fortuneChild)
		return;
	const std::string marker = "new-horizons:fortune-child:" + std::to_string(heroType->getId().getNum());
	const int luck = getFortuneChildLuckBonus();
	for(const auto & bonus : getExportedBonusList())
		if(bonus && bonus->type == BonusType::LUCK && bonus->stacking == marker)
			bonus->val = luck;
	nodeHasChanged();
}


void CGHeroInstance::attachCommanderToArmy()
{
	if (commander)
		commander->setArmy(this);
}

bool CGHeroInstance::hasVisions(const CGObjectInstance * target, BonusSubtypeID subtype) const
{
	//VISIONS spell support
	const int visionsMultiplier = valOfBonuses(BonusType::VISIONS, subtype);

	int visionsRange = visionsMultiplier * heroAttributes::rating(*this, PrimarySkill::SPELL_POWER) / getEffectPowerDivisor(nullptr);

	if (visionsMultiplier > 0)
		vstd::amax(visionsRange, 3); //minimum range is 3 tiles, but only if VISIONS bonus present

	const int distance = static_cast<int>(target->anchorPos().dist2d(visitablePos()));

	//logGlobal->debug(boost::str(boost::format("Visions: dist %d, mult %d, range %d") % distance % visionsMultiplier % visionsRange));

	return (distance < visionsRange) && (target->anchorPos().z == anchorPos().z);
}

std::string CGHeroInstance::getHeroTypeName() const
{
	if(ID == Obj::HERO || ID == Obj::PRISON)
		return getHeroType()->getJsonKey();

	return "";
}

void CGHeroInstance::afterAddToMap(CMap * map)
{
	map->heroAddedToMap(this);
}

void CGHeroInstance::afterRemoveFromMap(CMap* map)
{
	map->heroRemovedFromMap(this);
}

void CGHeroInstance::setHeroTypeName(const std::string & identifier)
{
	if(ID == Obj::HERO || ID == Obj::PRISON)
	{
		auto rawId = LIBRARY->identifiers()->getIdentifier(ModScope::scopeMap(), "hero", identifier);

		if(rawId)
			subID = rawId.value();
		else
		{
			throw std::runtime_error("Couldn't resolve hero identifier " + identifier);
		}
	}
}

void CGHeroInstance::updateFrom(const JsonNode & data)
{
	CGObjectInstance::updateFrom(data);
}

void CGHeroInstance::serializeCommonOptions(JsonSerializeFormat & handler)
{
	if(!handler.saving)
	{
		const auto & week = handler.getCurrent()["reinforcementDrillLastWeek"];
		if(!week.isNull() && (week.getType() != JsonNode::JsonType::DATA_INTEGER
			|| week.Integer() < -1 || week.Integer() > std::numeric_limits<int32_t>::max()))
			throw std::runtime_error("Invalid Reinforcement Drill JSON use week");
	}
	handler.serializeInt("reinforcementDrillLastWeek", trainingDrillLastWeek, -1);
	setTrainingDrillLastWeek(trainingDrillLastWeek);
	handler.serializeString("biography", biographyCustomTextId);
	handler.serializeInt("experience", exp, 0);

	if(!handler.saving && exp != UNINITIALIZED_EXPERIENCE) //do not gain levels if experience is not initialized
	{
		while (gainsLevel())
		{
			++level;
		}
	}

	handler.serializeString("name", nameCustomTextId);
	handler.serializeInt("gender", gender, 0);
	handler.serializeId("portrait", customPortraitSource, HeroTypeID::NONE);

	//primary skills
	if(handler.saving)
	{
		const bool haveSkills = hasBonus(Selector::type()(BonusType::PRIMARY_SKILL).And(Selector::sourceType()(BonusSource::HERO_BASE_SKILL)));

		if(haveSkills)
		{
			auto primarySkills = handler.enterStruct("primarySkills");

			for(auto skill : PrimarySkill::ALL_SKILLS())
			{
				int value = valOfBonuses(Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(skill)).And(Selector::sourceType()(BonusSource::HERO_BASE_SKILL)));

				handler.serializeInt(NPrimarySkill::names[skill.getNum()], value, 0);
			}
		}
	}
	else
	{
		auto primarySkills = handler.enterStruct("primarySkills");

		if(handler.getCurrent().getType() == JsonNode::JsonType::DATA_STRUCT)
		{
			for(int i = 0; i < GameConstants::PRIMARY_SKILLS; ++i)
			{
				int value = 0;
				handler.serializeInt(NPrimarySkill::names[i], value, 0);
				pushPrimSkill(static_cast<PrimarySkill>(i), value);
			}
		}
	}

	//secondary skills
	if(handler.saving)
	{
		//does hero have default skills?
		bool defaultSkills = false;
		bool normalSkills = false;
		for(const auto & p : secSkills)
		{
			if(p.first == SecondarySkill(SecondarySkill::NONE))
				defaultSkills = true;
			else
				normalSkills = true;
		}

		if(defaultSkills && normalSkills)
			logGlobal->error("Mixed default and normal secondary skills");

		//in json default skills means no field/null
		if(!defaultSkills)
		{
			//enter array here as handler initialize it
			auto secondarySkills = handler.enterArray("secondarySkills");
			secondarySkills.syncSize(secSkills, JsonNode::JsonType::DATA_VECTOR);

			for(size_t skillIndex = 0; skillIndex < secondarySkills.size(); ++skillIndex)
			{
				JsonArraySerializer inner = secondarySkills.enterArray(skillIndex);
				SecondarySkill skillId = secSkills.at(skillIndex).first;

				handler.serializeId("skill", skillId);
				std::string skillLevel = NSecondarySkill::levels.at(secSkills.at(skillIndex).second);
				handler.serializeString("level", skillLevel);
			}
		}
	}
	else
	{
		auto secondarySkills = handler.getCurrent()["secondarySkills"];

		secSkills.clear();
		if(secondarySkills.getType() == JsonNode::JsonType::DATA_NULL)
		{
			secSkills.emplace_back(SecondarySkill::NONE, -1);
		}
		else
		{
			auto addSkill = [this](const std::string & skillId, const std::string & levelId)
			{
				const int rawId = SecondarySkill::decode(skillId);
				if(rawId < 0)
				{
					logGlobal->error("Invalid secondary skill %s", skillId);
					return;
				}

				const int level = vstd::find_pos(NSecondarySkill::levels, levelId);
				if(level < 0)
				{
					logGlobal->error("Invalid secondary skill level%s", levelId);
					return;
				}

				secSkills.emplace_back(SecondarySkill(rawId), level);
			};

			if(secondarySkills.getType() == JsonNode::JsonType::DATA_VECTOR)
			{
				for(const auto & p : secondarySkills.Vector())								
				{
					auto skillMap = p.Struct();
					addSkill(skillMap["skill"].String(), skillMap["level"].String());
				}
			}
			else if(secondarySkills.getType() == JsonNode::JsonType::DATA_STRUCT)
			{
				for(const auto & p : secondarySkills.Struct())
				{
					addSkill(p.first, p.second.String());
				};
			}
		}
	}

	handler.serializeIdArray("spellBook", spells);

	if(handler.saving)
	{
		// FIXME: EditorCallback (used in map editor) has no access to GameState.
		// serializeJsonArtifacts expects non-const CMap *
		// Find some cleaner solution
		if(auto * ecb = dynamic_cast<EditorCallback *>(cb))
			serializeJsonArtifacts(handler, "artifacts", const_cast<CMap *>(ecb->getMapConstPtr()));
		else
			serializeJsonArtifacts(handler, "artifacts", &cb->gameState().getMap());
	}
}

void CGHeroInstance::serializeJsonOptions(JsonSerializeFormat & handler)
{
	if(!handler.saving)
		protectedAdventureFlightLayer = EPathfindingLayer::LAND;
	serializeCommonOptions(handler);

	serializeJsonOwner(handler);

	if(ID == Obj::HERO || ID == Obj::PRISON)
	{
		std::string typeName;
		if(handler.saving)
			typeName = getHeroTypeName();
		handler.serializeString("type", typeName);
		if(!handler.saving)
			setHeroTypeName(typeName);
	}

	if(!handler.saving)
	{
		if(!appearance)
		{
			// crossoverDeserialize
			appearance = LIBRARY->objtypeh->getHandlerFor(Obj::HERO, getHeroClassID())->getTemplates().front();
		}
	}

	CArmedInstance::serializeJsonOptions(handler);

	{
		ui32 rawPatrolRadius = NO_PATROLLING;

		if(handler.saving)
		{
			rawPatrolRadius = patrol.patrolling ? patrol.patrolRadius : NO_PATROLLING;
		}

		handler.serializeInt("patrolRadius", rawPatrolRadius, NO_PATROLLING);

		if(!handler.saving)
		{
			patrol.patrolling = (rawPatrolRadius != NO_PATROLLING);
			patrol.initialPos = visitablePos();
			patrol.patrolRadius = patrol.patrolling ? rawPatrolRadius : 0;
		}
	}
}

void CGHeroInstance::serializeJsonDefinition(JsonSerializeFormat & handler)
{
	serializeCommonOptions(handler);
}

bool CGHeroInstance::isMissionCritical() const
{
	for(const TriggeredEvent & event : cb->getMapHeader()->triggeredEvents)
	{
		if (event.effect.type != EventEffect::DEFEAT)
			continue;

		auto const & testFunctor = [&](const EventCondition & condition)
		{
				if ((condition.condition == EventCondition::CONTROL || condition.condition == EventCondition::CONTROL_CURRENT) && condition.objectID != ObjectInstanceID::NONE)
					return (id != condition.objectID);

			if (condition.condition == EventCondition::HAVE_ARTIFACT)
			{
				if(hasArt(condition.objectType.as<ArtifactID>()))
					return true;
			}

			if(condition.condition == EventCondition::IS_HUMAN)
				return true;

			return false;
		};

		if(event.trigger.test(testFunctor))
			return true;
	}
	return false;
}


bool CGHeroInstance::isCampaignYog() const
{
	const StartInfo *si = cb->getStartInfo();
	return si && si->campState &&si->campState->getYogWizardID() == getHeroTypeID();
}

bool CGHeroInstance::isCampaignGem() const
{
	const StartInfo *si = cb->getStartInfo();
	return si && si->campState &&si->campState->getGemSorceressID() == getHeroTypeID();
}

std::vector<CreatureID> CGHeroInstance::providedCreatures() const
{
	return {};
}

const IOwnableObject * CGHeroInstance::asOwnable() const
{
	return this;
}

const std::set<SpellID> & CGHeroInstance::getRawStartingSpellIds() const
{
	return spells;
}

int CGHeroInstance::getRawBasePrimarySkillValue(PrimarySkill which) const
{
	std::string cachingStr = "CGHeroInstance::getBasePrimarySkillValue" + std::to_string(which.getNum());
	auto selector = Selector::typeSubtype(BonusType::PRIMARY_SKILL, BonusSubtypeID(which)).And(Selector::sourceType()(BonusSource::HERO_BASE_SKILL));
	return valOfBonuses(selector, cachingStr);
}

int CGHeroInstance::getBasePrimarySkillValue(PrimarySkill which) const
{
	const auto rawValue = getRawBasePrimarySkillValue(which);
	if(usesPrimaryGrowth())
		return std::clamp(rawValue, 0, static_cast<int>(compiledDevelopment()->maximumPrimary()));
	auto minSkillValue = LIBRARY->engineSettings()->getVectorValue(EGameSettings::HEROES_MINIMAL_PRIMARY_SKILLS, which.getNum());
	auto maxSkillValue = LIBRARY->engineSettings()->getVectorValue(EGameSettings::HEROES_MAXIMAL_PRIMARY_SKILLS, which.getNum());
	return std::clamp(rawValue, minSkillValue, std::max(minSkillValue, maxSkillValue));
}

ArtifactID CGHeroInstance::getReplacedWarMachine(ArtifactID artifactID) const
{
	ArtifactID replacedArtifact;
	auto art = artifactID.toArtifact();

	for(auto slot : art->getPossibleSlots().at(ArtBearer::HERO))
	{
		const auto * currentArtifact = getArt(slot);

		if(currentArtifact == nullptr)
			return ArtifactID();
		else
			replacedArtifact = currentArtifact->getTypeId();
	}
	return replacedArtifact;
}
