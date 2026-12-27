/*
 * CPlayerState.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "CPlayerState.h"
#include "mapObjects/NewHorizonsEstatesPolicy.h"
#include "mapObjects/EstatesStewardship.h"
#include "mapObjects/GovernorAppointments.h"
#include "GameLibrary.h"
#include "IGameSettings.h"
#include "StartInfo.h"
#include "entities/ResourceTypeHandler.h"
#include "callback/IGameInfoCallback.h"
#include "mapObjects/CGHeroInstance.h"
#include "mapObjects/CGTownInstance.h"
#include "mapObjects/TownSpecialization.h"
#include "gameState/CGameState.h"
#include "gameState/QuestInfo.h"
#include "texts/CGeneralTextHandler.h"
#include "json/JsonNode.h"

#include <stdexcept>

PlayerState::PlayerState(IGameInfoCallback *cb)
	: CBonusSystemNode(BonusNodeType::PLAYER)
	, GameCallbackHolder(cb)
	, color(-1)
	, human(false)
	, cheated(false)
	, playerLocalSettings(std::make_unique<JsonNode>())
	, enteredWinningCheatCode(false)
	, enteredLosingCheatCode(false)
	, status(EPlayerStatus::INGAME)
{
}

PlayerState::~PlayerState() = default;

int IGameInfoCallback::getHeroRecruitmentGoldCost(PlayerColor player) const
{
	return getHeroRecruitmentGoldCost(player, nullptr);
}

int IGameInfoCallback::getHeroRecruitmentGoldCost(PlayerColor player, const CGTownInstance * town) const
{
	const auto * state = getPlayerState(player, false);
	int cost = state && state->firstTavernHireAvailable
		? GameConstants::FIRST_HERO_GOLD_COST : GameConstants::HERO_GOLD_COST;
	if(town)
		if(const auto specialty = newHorizonsTowns::specializationRule(*town);
			specialty && specialty->heroHireDiscountPercent > 0)
		{
			const int remaining = std::max(0, 100 - specialty->heroHireDiscountPercent);
			cost = (cost / 100) * remaining + ((cost % 100) * remaining + 99) / 100;
		}
	return cost;
}

void PlayerState::validateFirstTavernHireSerialization(bool supported) const
{
	if(!supported && firstTavernHireAvailable)
		throw std::runtime_error("First Tavern hire availability requires save format 1185");
}

void CGameState::validateFirstTavernHireSerialization(bool supported) const
{
	for(const auto & [color, player] : players)
		player.validateFirstTavernHireSerialization(supported);
}

std::string PlayerState::nodeName() const
{
	return "Player " + color.toString();
}

PlayerColor PlayerState::getId() const
{
	return color;
}

int32_t PlayerState::getIndex() const
{
	return color.getNum();
}

int32_t PlayerState::getIconIndex() const 
{
	return color.getNum();
}

std::string PlayerState::getJsonKey() const
{
	return color.toString();
}

std::string PlayerState::getModScope() const
{
	return "core";
}

std::string PlayerState::getNameTranslated() const
{
	return LIBRARY->generaltexth->translate(getNameTextID());
}

std::string PlayerState::getNameTextID() const
{
	return TextIdentifier("core.plcolors", color.getNum()).get();
}

void PlayerState::registerIcons(const IconRegistar & cb) const
{
	//We cannot register new icons for players
}

TeamID PlayerState::getTeam() const
{
	return team;
}

bool PlayerState::isHuman() const
{
	return human;
}

const IBonusBearer * PlayerState::getBonusBearer() const
{
	return this;
}

int PlayerState::getResourceAmount(int type) const
{
	return resources[type];
}

template<typename T>
std::vector<T> PlayerState::getObjectsOfType() const
{
	std::vector<T> result;
	for (const ObjectInstanceID & objectID : ownedObjects)
	{
		auto objectPtr = cb->gameState().getObjInstance(objectID);
		auto casted = dynamic_cast<T>(objectPtr);
		if (casted)
			result.push_back(casted);
	}
	return result;
}

std::vector<const CGHeroInstance *> PlayerState::getHeroes() const
{
	// A player may own a hundred objects and this is asked for at every step of a hero: look at the kind before the class.
	std::vector<const CGHeroInstance *> result;
	for(const ObjectInstanceID & objectID : ownedObjects)
	{
		const auto * object = cb->gameState().getObjInstance(objectID);
		if(!object || (object->ID != MapObjectID::HERO && object->ID != MapObjectID::RANDOM_HERO && object->ID != MapObjectID::PRISON))
			continue;
		if(const auto * hero = dynamic_cast<const CGHeroInstance *>(object))
			result.push_back(hero);
	}
	return result;
}

std::vector<const CGTownInstance *> PlayerState::getTowns() const
{
	// optimized due to numerous AI access
	using T = const CGTownInstance *;
	std::vector<T> result;
	for (const ObjectInstanceID & objectID : ownedObjects)
	{
		const auto * objectPtr = cb->gameState().getObjInstance(objectID);
		if (objectPtr->ID != MapObjectID::TOWN)
			continue;

		assert(dynamic_cast<T>(objectPtr) != nullptr);
		auto casted = static_cast<T>(objectPtr);
		result.push_back(casted);
	}
	return result;
}

std::vector<CGHeroInstance *> PlayerState::getHeroes()
{
	std::vector<CGHeroInstance *> result;
	for(const auto * hero : std::as_const(*this).getHeroes())
		result.push_back(const_cast<CGHeroInstance *>(hero));
	return result;
}

std::vector<CGTownInstance *> PlayerState::getTowns()
{
	return getObjectsOfType<CGTownInstance *>();
}

std::vector<const CGObjectInstance *> PlayerState::getOwnedObjects() const
{
	return getObjectsOfType<const CGObjectInstance *>();
}

ResourceSet PlayerState::dailyResourceIncome(const ResourceSet & extraIncome) const
{
	ResourceSet income = extraIncome;
	const auto townCount = getTowns().size();
	for(auto & k : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		income += valOfBonuses(BonusType::RESOURCES_CONSTANT_BOOST, BonusSubtypeID(k));
		income += valOfBonuses(BonusType::RESOURCES_TOWN_MULTIPLYING_BOOST, BonusSubtypeID(k)) * townCount;
	}

	ResourceSet incomeHandicapped = income;
	incomeHandicapped.applyHandicap(cb->getPlayerSettings(color)->handicap.percentIncome);

	for(const auto * object : getOwnedObjects())
		incomeHandicapped += object->asOwnable()->dailyIncome();

	if (!isHuman())
	{
		// Initialize bonuses for different resources
		// Extra income is part of the resources the match gives, not of how the computer plays.
		const std::string & difficultyName = difficultyChoices::configRow(cb->getStartInfo()->startingResources);
		const JsonNode & weeklyBonusesConfig = cb->getSettings().getValue(EGameSettings::RESOURCES_WEEKLY_BONUSES_AI);
		const JsonNode & difficultyConfig = weeklyBonusesConfig[difficultyName];

		// Distribute weekly bonuses over 7 days, depending on the current day of the week
		auto calendar = cb->getCalendar();
		for (GameResID i : LIBRARY->resourceTypeHandler->getAllObjects())
		{
			const std::string & name = i.toResource()->getJsonKey();
			int64_t weeklyBonus = difficultyConfig[name].Integer();
			int64_t dayOfWeek = calendar.getDayOfWeek();
			int64_t dailyIncome = incomeHandicapped[i];
			int64_t amountTillToday = dailyIncome * weeklyBonus * (dayOfWeek-1) / calendar.getDaysInWeek() / 100;
			int64_t amountAfterToday = dailyIncome * weeklyBonus * dayOfWeek / calendar.getDaysInWeek() / 100;
			int64_t dailyBonusToday = amountAfterToday - amountTillToday;
			int64_t totalIncomeToday = std::min(GameConstants::PLAYER_RESOURCES_CAP, incomeHandicapped[i] + dailyBonusToday);
			incomeHandicapped[i] = totalIncomeToday;
		}
	}

	return incomeHandicapped;
}

void PlayerState::addOwnedObject(CGObjectInstance * object)
{
	assert(object->asOwnable() != nullptr);
	ownedObjects.push_back(object->id);
	markObjectControlled(object->id);
}

void PlayerState::removeOwnedObject(CGObjectInstance * object)
{
	newHorizonsGovernors::recordRemovedGovernorObject(*this, *object);
	vstd::erase(ownedObjects, object->id);
	// Ownership/removal packets apply this on both replicas. An old appointment
	// cannot reactivate if its former steward or town is acquired again later.
	std::erase_if(estates.stewards, [object](const auto & entry)
	{
		return entry.first == object->id || entry.second == object->id;
	});
}

bool PlayerState::validStewardAssignments(const newHorizonsEstates::KingdomState & candidate) const
{
	const auto heroes = getHeroes();
	const auto towns = getTowns();
	for(const auto & [townID, heroID] : candidate.stewards)
	{
		const auto town = std::find_if(towns.begin(), towns.end(), [townID](const auto * value) { return value->id == townID; });
		const auto hero = std::find_if(heroes.begin(), heroes.end(), [heroID](const auto * value) { return value->id == heroID; });
		if(town == towns.end() || hero == heroes.end() || (*town)->getOwner() != color || (*hero)->getOwner() != color
			|| !newHorizonsEstates::eligibleSteward(*hero))
			return false;
	}
	return true;
}

void PlayerState::clearInvalidStewards()
{
	std::erase_if(estates.stewards, [this](const auto & entry)
	{
		newHorizonsEstates::KingdomState single;
		single.stewards.insert(entry);
		const bool invalid = !validStewardAssignments(single);
		if(invalid)
			newHorizonsGovernors::recordEndedAppointment(cb->gameState(), entry.first, entry.second);
		return invalid;
	});
}

void PlayerState::markObjectControlled(ObjectInstanceID objectID)
{
	if(objectID != ObjectInstanceID::NONE)
		everControlledObjects.insert(objectID);
}

bool PlayerState::hasEverControlled(ObjectInstanceID objectID) const
{
	return everControlledObjects.count(objectID) != 0;
}
bool PlayerState::wasKeymasterVisited(MapObjectSubID keymasterColor) const
{
	return visitedObjectsGlobal.count({Obj::KEYMASTER, keymasterColor}) != 0;
}


void PlayerState::validateOwnedBonusSerialization(BonusSerializationContext context) const
{
	if(context.adjacencyFiltersSupported && context.ordinaryRangedSpecialtiesSupported
		&& context.ordinaryMaintenanceSpecialtiesSupported && context.ordinaryCombatSpecialtiesSupported
		&& context.extendedOrdinarySpecialtiesSupported && context.passiveFactionSkillsSupported) return;
	validateExportedBonusSerialization(context);
	for(const auto & bonus : battleBonuses)
		bonus.validateAdjacencyCapabilitySerialization(context);
}
