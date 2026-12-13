/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include <gtest/gtest.h>

#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../AI/Nullkiller2/ElementalNexusAI.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/IClient.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/gameState/UpgradeInfo.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/ElementalNexus.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/ElementalNexusPacks.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/ESerializationVersion.h"
#include "../../server/CGameHandler.h"

namespace
{
using newHorizonsElementalNexus::Mode;

const PlayerColor PLAYER(0);
const PlayerColor OTHER_PLAYER(1);
const int3 TOWN_POS{12, 12, 0};
const int3 OTHER_TOWN_POS{26, 26, 0};

CreatureID creature(const char * id)
{
	return CreatureID(CreatureID::decode(id));
}

/// Delivers callback requests through the ordinary authoritative dispatch, as the internal connection does.
class LoopbackClient final : public IClient
{
	std::shared_ptr<CGameState> state;
	GameHandlerTestServer server;
	CGameHandler handler;

public:
	int requests = 0;

	explicit LoopbackClient(const std::shared_ptr<CGameState> & state)
		: state(state), server(state, PLAYER), handler(server, state)
	{
		state->actingPlayers.insert(PLAYER);
	}

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &,
		const BattleStateInfoForRetreat &) override
	{
		return std::nullopt;
	}

	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		request.player = player;
		request.requestID = ++requests;
		state->actingPlayers.insert(PLAYER);
		auto copy = CMemorySerializer::deepCopy(request);
		handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, *copy);
		return requests;
	}
};

class ConfluxFaerieNexusTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGTownInstance * otherTown = nullptr;

	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(false));
		loaded->overrideGameSetting(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT, JsonNode(100));
		loaded->overrideGameSetting(EGameSettings::CREATURES_ALLOW_RANDOM_SPECIAL_WEEKS, JsonNode(false));
		for(auto * object : loaded->getObjects<CGTownInstance>())
		{
			object->removeAllBuildings();
			object->addBuilding(BuildingID::VILLAGE_HALL);
		}
	}

	void startGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PLAYER).playerActive(OTHER_PLAYER)
			.town(TOWN_POS, FactionID::CONFLUX, PLAYER).townGarrison({})
			.town(OTHER_TOWN_POS, FactionID::CONFLUX, OTHER_PLAYER).townGarrison({});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>(TOWN_POS);
		otherTown = expectAt<CGTownInstance>(OTHER_TOWN_POS);
		ASSERT_TRUE(town && otherTown);
		gameState()->getPlayerState(PLAYER)->resources = TResources();
		gameState()->getPlayerState(PLAYER)->resources[EGameResID::GOLD] = 100000;
		gameState()->getPlayerState(PLAYER)->resources[EGameResID::MERCURY] = 100;
		gameState()->getPlayerState(PLAYER)->resources[EGameResID::CRYSTAL] = 100;
	}

	/// Row index of the town line whose first form is the given creature.
	int rowOf(const char * base) const
	{
		const auto & rows = town->getTown()->creatures;
		for(size_t row = 0; row < rows.size(); ++row)
			if(!rows[row].empty() && rows[row].front() == creature(base))
				return static_cast<int>(row);
		ADD_FAILURE() << "No town row starts with " << base;
		return -1;
	}

	static void build(CGameHandler & handler, CGTownInstance * target, std::initializer_list<BuildingID> buildings)
	{
		for(const auto building : buildings)
			ASSERT_TRUE(handler.buildStructure(target->id, building, true)) << building.getNum();
	}

	void advanceToNextWeek(CGameHandler & handler)
	{
		// Days count from one; a new week starts on day 1, 8, 15 and so on.
		const auto daysInWeek = gameState()->getCalendar().getDaysInWeek();
		const auto day = gameState()->day;
		const auto target = day == 0 ? 1 : ((day - 1) / daysInWeek + 1) * daysInWeek + 1;
		while(gameState()->day < target)
			handler.onNewTurn();
	}

	static int nexusEntry(const GrowthInfo & growth)
	{
		int total = 0;
		for(const auto & entry : growth.entries)
			if(entry.description.find("Elemental Nexus") != std::string::npos)
				total += entry.count;
		return total;
	}
};
}

TEST_F(ConfluxFaerieNexusTest, FaerieCompletesThePixieLineWithItsStatsCostsAndFaerieDust)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto pixie = creature("core:pixie");
	const auto sprite = creature("core:sprite");
	const auto faerie = creature("new-horizons:faerie");
	ASSERT_TRUE(faerie.hasValue());
	const auto * faerieType = faerie.toCreature();
	EXPECT_EQ(faerieType->getFactionID(), FactionID::CONFLUX);
	EXPECT_EQ(faerieType->getLevel(), 1);
	EXPECT_EQ(faerieType->getGrowth(), 14);
	EXPECT_EQ(faerieType->getBaseMeleeAttack(), 3);
	EXPECT_EQ(faerieType->getBaseRangedAttack(), 3);
	EXPECT_EQ(faerieType->getBaseDefense(), 3);
	EXPECT_EQ(faerieType->getBaseHitPoints(), 4);
	EXPECT_EQ(faerieType->getBaseSpeed(), 10);
	EXPECT_EQ(faerieType->getBaseDamageMin(), 2);
	EXPECT_EQ(faerieType->getBaseDamageMax(), 3);
	EXPECT_EQ(faerieType->getRecruitCost(EGameResID::GOLD), 60);
	EXPECT_FALSE(faerieType->hasUpgrades());
	EXPECT_TRUE(pixie.toCreature()->isMyDirectUpgrade(sprite.toCreature()));
	EXPECT_TRUE(sprite.toCreature()->isMyDirectUpgrade(faerie.toCreature()));
	EXPECT_TRUE(pixie.toCreature()->isMyDirectOrIndirectUpgrade(faerie.toCreature()));
	EXPECT_EQ(town->getTown()->creatures.at(0), (std::vector<CreatureID>{pixie, sprite, faerie}));

	const auto * bonuses = faerieType->getBonusBearer();
	EXPECT_TRUE(bonuses->hasBonusOfType(BonusType::FLYING));
	EXPECT_TRUE(bonuses->hasBonusOfType(BonusType::BLOCKS_RETALIATION));
	const auto dust = bonuses->getBonuses(Selector::typeSubtype(BonusType::SPELL_AFTER_ATTACK, BonusSubtypeID(SpellID(SpellID::BLIND))));
	ASSERT_EQ(dust->size(), 1u);
	EXPECT_EQ(dust->front()->val, 20);
	EXPECT_EQ(bonuses->valOfBonuses(BonusType::CREATURE_ENCHANT_POWER), 1);

	// Town upgrades are one step at a time: Pixie to Sprite, then Sprite to Faerie at the cost difference.
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	build(handler, town, {BuildingID::DWELL_LVL_1, BuildingID::DWELL_LVL_1_UP});
	ASSERT_TRUE(town->setCreature(SlotID(0), pixie, 10));
	ASSERT_TRUE(town->setCreature(SlotID(1), sprite, 10));
	UpgradeInfo pixieOffer(pixie);
	gameState()->fillUpgradeInfo(town, SlotID(0), pixieOffer);
	EXPECT_TRUE(vstd::contains(pixieOffer.getAvailableUpgrades(), sprite));
	UpgradeInfo spriteOffer(sprite);
	gameState()->fillUpgradeInfo(town, SlotID(1), spriteOffer);
	EXPECT_FALSE(spriteOffer.canUpgrade());

	build(handler, town, {BuildingID::MAGES_GUILD_1, BuildingID::MAGES_GUILD_2, BuildingID::DWELL_LVL_1_UP2});
	UpgradeInfo faerieOffer(sprite);
	gameState()->fillUpgradeInfo(town, SlotID(1), faerieOffer);
	ASSERT_TRUE(vstd::contains(faerieOffer.getAvailableUpgrades(), faerie));
	const auto unitPrice = faerieType->getFullRecruitCost() - sprite.toCreature()->getFullRecruitCost();
	EXPECT_EQ(faerieOffer.getUpgradeCostsFor(faerie), unitPrice);
	const auto before = gameState()->getPlayerState(PLAYER)->resources;
	ASSERT_TRUE(handler.upgradeCreature(town->id, SlotID(1), faerie));
	EXPECT_EQ(town->getCreature(SlotID(1))->getId(), faerie);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, before - unitPrice * 10);

	// The dwelling offers its forms in line order, so the best form is last.
	EXPECT_EQ(town->creatures.at(0).second, (std::vector<CreatureID>{pixie, sprite, faerie}));
}

TEST_F(ConfluxFaerieNexusTest, FaerieGardenAndNexusPrerequisitesCostsAndRetiredGarden)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto & buildings = town->getTown()->buildings;
	TResources garden;
	garden[EGameResID::GOLD] = 2000;
	garden[EGameResID::MERCURY] = 5;
	TResources nexus;
	nexus[EGameResID::GOLD] = 3000;
	nexus[EGameResID::MERCURY] = 5;
	nexus[EGameResID::CRYSTAL] = 5;
	EXPECT_EQ(buildings.at(BuildingID::DWELL_LVL_1_UP2)->resources, garden);
	EXPECT_EQ(buildings.at(BuildingID::DWELL_LVL_1_UP2)->upgrade, BuildingID::DWELL_LVL_1_UP);
	EXPECT_EQ(buildings.at(BuildingID::SPECIAL_3)->resources, nexus);

	EXPECT_EQ(gameState()->canBuildStructure(town, BuildingID::DWELL_LVL_1_UP2), EBuildingState::PREREQUIRES);
	EXPECT_EQ(gameState()->canBuildStructure(town, BuildingID::SPECIAL_3), EBuildingState::PREREQUIRES);
	// The Pixie dwelling itself requires the Fort.
	build(handler, town, {BuildingID::FORT, BuildingID::DWELL_LVL_1, BuildingID::DWELL_LVL_1_UP});
	EXPECT_EQ(gameState()->canBuildStructure(town, BuildingID::DWELL_LVL_1_UP2), EBuildingState::PREREQUIRES);
	build(handler, town, {BuildingID::MAGES_GUILD_1});
	EXPECT_EQ(gameState()->canBuildStructure(town, BuildingID::DWELL_LVL_1_UP2), EBuildingState::PREREQUIRES);
	build(handler, town, {BuildingID::MAGES_GUILD_2});
	town->built = 0;
	EXPECT_EQ(gameState()->canBuildStructure(town, BuildingID::DWELL_LVL_1_UP2), EBuildingState::ALLOWED);
	EXPECT_EQ(gameState()->canBuildStructure(town, BuildingID::SPECIAL_3), EBuildingState::ALLOWED);

	// The Garden of Life cannot be built in new matches, by request or by the AI, and leaves the hall.
	EXPECT_EQ(buildings.at(BuildingID::HORDE_1)->mode, CBuilding::BUILD_SPECIAL);
	EXPECT_EQ(gameState()->canBuildStructure(town, BuildingID::HORDE_1), EBuildingState::FORBIDDEN);
	EXPECT_FALSE(handler.buildStructure(town->id, BuildingID::HORDE_1));
	EXPECT_FALSE(town->hasBuilt(BuildingID::HORDE_1));
	bool nexusInHall = false;
	for(const auto & row : town->getTown()->clientInfo.hallSlots)
		for(const auto & slot : row)
		{
			EXPECT_FALSE(vstd::contains(slot, BuildingID::HORDE_1));
			nexusInHall |= vstd::contains(slot, BuildingID::SPECIAL_3);
		}
	EXPECT_TRUE(nexusInHall);

	const auto resources = gameState()->getPlayerState(PLAYER)->resources;
	ASSERT_TRUE(handler.buildStructure(town->id, BuildingID::DWELL_LVL_1_UP2));
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, resources - garden);
}

TEST_F(ConfluxFaerieNexusTest, LegacyGardenOfLifeKeepsItsGrowthThroughSaveAndLoad)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	build(handler, town, {BuildingID::DWELL_LVL_1});
	const auto withoutGarden = town->getGrowthInfo(0).unscaledGrowth();
	// A saved match may already own the Garden; it keeps adding its weekly growth to the whole line.
	town->addBuilding(BuildingID::HORDE_1);
	EXPECT_EQ(town->getGrowthInfo(0).unscaledGrowth(), withoutGarden + 4);

	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	const auto * restoredTown = restored.getTown(town->id);
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_TRUE(restoredTown->hasBuilt(BuildingID::HORDE_1));
	EXPECT_EQ(restoredTown->getGrowthInfo(0).unscaledGrowth(), withoutGarden + 4);
	EXPECT_TRUE(restoredTown->elementalNexus.isDefault());
}

TEST_F(ConfluxFaerieNexusTest, NexusGrowthInEveryModeCoversAllFormsOfEachElementalLine)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const std::array<std::pair<Mode, const char *>, 4> lines = {{
		{Mode::AIR, "core:airElemental"}, {Mode::WATER, "core:waterElemental"},
		{Mode::FIRE, "core:fireElemental"}, {Mode::EARTH, "core:earthElemental"}}};
	for(const auto & [mode, base] : lines)
	{
		const auto row = rowOf(base);
		ASSERT_GE(row, 0);
		for(const auto form : town->getTown()->creatures.at(row))
			EXPECT_EQ(newHorizonsElementalNexus::elementalLine(*town, form), mode) << form.toCreature()->getJsonKey();
		build(handler, town, {BuildingID::getDwellingFromLevel(row, 0)});
	}
	EXPECT_FALSE(newHorizonsElementalNexus::elementalLine(*town, creature("core:pixie")));
	EXPECT_FALSE(newHorizonsElementalNexus::elementalLine(*otherTown, creature("core:psychicElemental")));

	std::map<int, int> baseline;
	for(const auto & [mode, base] : lines)
		baseline[rowOf(base)] = town->getGrowthInfo(rowOf(base)).unscaledGrowth();
	for(const auto & [mode, base] : lines)
		EXPECT_EQ(nexusEntry(town->getGrowthInfo(rowOf(base))), 0) << "Not built yet";

	build(handler, town, {BuildingID::MAGES_GUILD_1, BuildingID::MAGES_GUILD_2, BuildingID::SPECIAL_3});
	ASSERT_TRUE(newHorizonsElementalNexus::isBuilt(*town));
	for(const auto mode : newHorizonsElementalNexus::allModes)
	{
		town->elementalNexus.mode = mode;
		for(const auto & [line, base] : lines)
		{
			const auto row = rowOf(base);
			const int expected = mode == Mode::RAINBOW ? 1 : (mode == line ? 4 : 0);
			EXPECT_EQ(town->getGrowthInfo(row).unscaledGrowth(), baseline[row] + expected)
				<< "mode " << static_cast<int>(mode) << " row " << row;
			EXPECT_EQ(nexusEntry(town->getGrowthInfo(row)), expected);
		}
		EXPECT_EQ(newHorizonsElementalNexus::modeGrowth(*town, mode, creature("core:sprite")), 0);
	}
}

TEST_F(ConfluxFaerieNexusTest, ModeChangesOncePerWeekAndAppliesFromTheNextWeeksGrowth)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto fireRow = rowOf("core:fireElemental");
	const auto airRow = rowOf("core:airElemental");
	build(handler, town, {BuildingID::getDwellingFromLevel(fireRow, 0), BuildingID::getDwellingFromLevel(airRow, 0),
		BuildingID::MAGES_GUILD_1, BuildingID::MAGES_GUILD_2, BuildingID::SPECIAL_3});
	advanceToNextWeek(handler);
	const auto week = newHorizonsElementalNexus::currentWeek(*gameState());
	EXPECT_EQ(town->elementalNexus.mode, Mode::RAINBOW);

	LoopbackClient client(gameState());
	CCallback callback(gameState(), PLAYER, &client);
	const auto fireStock = town->creatures.at(fireRow).first;
	const auto airStock = town->creatures.at(airRow).first;
	callback.changeElementalNexusMode(town->id, Mode::FIRE);
	EXPECT_EQ(town->elementalNexus.mode, Mode::FIRE);
	EXPECT_EQ(town->elementalNexus.lastChangeWeek, week);
	// The change does not add stock now; it applies to the next weekly growth.
	EXPECT_EQ(town->creatures.at(fireRow).first, fireStock);
	EXPECT_EQ(town->creatures.at(airRow).first, airStock);

	// A second change in the same week is refused without mutation.
	callback.changeElementalNexusMode(town->id, Mode::AIR);
	EXPECT_EQ(town->elementalNexus.mode, Mode::FIRE);
	EXPECT_EQ(town->elementalNexus.lastChangeWeek, week);

	const auto fireGrowth = town->creatureGrowth(fireRow);
	const auto airGrowth = town->creatureGrowth(airRow);
	EXPECT_EQ(nexusEntry(town->getGrowthInfo(fireRow)), newHorizonsElementalNexus::FOCUSED_GROWTH);
	EXPECT_EQ(nexusEntry(town->getGrowthInfo(airRow)), 0);
	advanceToNextWeek(handler);
	EXPECT_EQ(town->creatures.at(fireRow).first, fireStock + fireGrowth);
	EXPECT_EQ(town->creatures.at(airRow).first, airStock + airGrowth);
	town->elementalNexus.mode = Mode::RAINBOW;
	EXPECT_EQ(town->creatureGrowth(fireRow), fireGrowth - 3);
	town->elementalNexus.mode = Mode::FIRE;

	// The next week allows another change.
	callback.changeElementalNexusMode(town->id, Mode::AIR);
	EXPECT_EQ(town->elementalNexus.mode, Mode::AIR);
	EXPECT_EQ(town->elementalNexus.lastChangeWeek, week + 1);
}

TEST_F(ConfluxFaerieNexusTest, CommandValidationRefusesIllegalRequestsWithoutMutation)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	LoopbackClient client(gameState());
	CCallback callback(gameState(), PLAYER, &client);
	const auto week = newHorizonsElementalNexus::currentWeek(*gameState());

	// Not built yet.
	EXPECT_FALSE(newHorizonsElementalNexus::refusal(*town, PLAYER, Mode::FIRE, week).empty());
	callback.changeElementalNexusMode(town->id, Mode::FIRE);
	EXPECT_TRUE(town->elementalNexus.isDefault());

	build(handler, town, {BuildingID::MAGES_GUILD_1, BuildingID::MAGES_GUILD_2, BuildingID::SPECIAL_3});
	build(handler, otherTown, {BuildingID::MAGES_GUILD_1, BuildingID::MAGES_GUILD_2, BuildingID::SPECIAL_3});
	EXPECT_TRUE(newHorizonsElementalNexus::refusal(*town, PLAYER, Mode::FIRE, week).empty());
	// The current mode, an unknown mode, and another player's town are refused.
	EXPECT_FALSE(newHorizonsElementalNexus::refusal(*town, PLAYER, Mode::RAINBOW, week).empty());
	EXPECT_FALSE(newHorizonsElementalNexus::refusal(*town, PLAYER, static_cast<Mode>(7), week).empty());
	EXPECT_FALSE(newHorizonsElementalNexus::refusal(*otherTown, PLAYER, Mode::FIRE, week).empty());
	callback.changeElementalNexusMode(town->id, Mode::RAINBOW);
	EXPECT_TRUE(town->elementalNexus.isDefault());
	callback.changeElementalNexusMode(otherTown->id, Mode::FIRE);
	EXPECT_TRUE(otherTown->elementalNexus.isDefault());

	// A forged out-of-range mode does not survive the wire.
	ChangeElementalNexusMode forged;
	forged.town = town->id;
	forged.mode = static_cast<Mode>(9);
	CMemorySerializer wire;
	EXPECT_THROW(wire.oser & forged, std::runtime_error);

	// A client update whose recorded previous state is stale is rejected by the state visitor.
	SetElementalNexusMode stale;
	stale.town = town->id;
	stale.owner = PLAYER;
	stale.before = {Mode::AIR, -1};
	stale.after = {Mode::FIRE, week};
	EXPECT_THROW(gameState()->apply(stale), std::runtime_error);
	EXPECT_TRUE(town->elementalNexus.isDefault());

	// A creature outside the town's Elemental rows has no line.
	EXPECT_FALSE(newHorizonsElementalNexus::elementalLine(*town, creature("core:pikeman")));
}

TEST_F(ConfluxFaerieNexusTest, NexusStateRoundTripsAndRefusesOlderFormats)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	build(handler, town, {BuildingID::MAGES_GUILD_1, BuildingID::MAGES_GUILD_2, BuildingID::SPECIAL_3});
	town->elementalNexus = {Mode::WATER, 3};

	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	ASSERT_NE(restored.getTown(town->id), nullptr);
	EXPECT_EQ(restored.getTown(town->id)->elementalNexus, (newHorizonsElementalNexus::State{Mode::WATER, 3}));
	EXPECT_TRUE(restored.getTown(otherTown->id)->elementalNexus.isDefault());

	SetElementalNexusMode update;
	update.town = town->id;
	update.owner = PLAYER;
	update.before = {Mode::RAINBOW, -1};
	update.after = {Mode::EARTH, 2};
	CMemorySerializer wire;
	wire.oser & update;
	SetElementalNexusMode read;
	wire.iser & read;
	EXPECT_EQ(read.town, update.town);
	EXPECT_EQ(read.after, update.after);
	EXPECT_EQ(read.before, update.before);

	const auto olderVersion = ESerializationVersion::NEW_HORIZONS_SECRET_TUNNEL;
	CMemorySerializer rejectedUpdate;
	rejectedUpdate.oser.version = olderVersion;
	EXPECT_THROW(rejectedUpdate.oser & update, std::runtime_error);
	CMemorySerializer rejectedTown;
	rejectedTown.oser.version = olderVersion;
	EXPECT_THROW(rejectedTown.oser & *town, std::runtime_error);

	// An older town record loads with the Rainbow default.
	CGTownInstance historicalTown(gameState().get());
	historicalTown.ID = Obj::TOWN;
	historicalTown.subID = town->subID;
	historicalTown.tempOwner = PLAYER;
	CMemorySerializer legacyWire;
	legacyWire.oser.version = olderVersion;
	const uint32_t sentinel = 0x4e455855;
	legacyWire.oser & historicalTown;
	legacyWire.oser & sentinel;
	CMemorySerializer legacyReader(legacyWire.extractBuffer());
	legacyReader.iser.version = olderVersion;
	legacyReader.iser.cb = gameState().get();
	CGTownInstance loaded(gameState().get());
	loaded.elementalNexus = {Mode::FIRE, 4};
	legacyReader.iser & loaded;
	uint32_t restoredSentinel = 0;
	legacyReader.iser & restoredSentinel;
	EXPECT_EQ(restoredSentinel, sentinel);
	EXPECT_TRUE(loaded.elementalNexus.isDefault());
}

TEST_F(ConfluxFaerieNexusTest, AIValuesModesByLineStrengthAndNeverRequestsAnIllegalChange)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	build(handler, town, {BuildingID::MAGES_GUILD_1, BuildingID::MAGES_GUILD_2, BuildingID::SPECIAL_3});
	LoopbackClient client(gameState());
	CCallback callback(gameState(), PLAYER, &client);

	// With no Elemental dwelling, Rainbow is kept and nothing is requested.
	EXPECT_EQ(NK2AI::preferredElementalNexusMode(*town), Mode::RAINBOW);
	NK2AI::focusElementalNexuses(callback, PLAYER);
	EXPECT_EQ(client.requests, 0);

	// With one built Elemental line, focusing it is worth more than Rainbow's +1.
	const auto fireRow = rowOf("core:fireElemental");
	build(handler, town, {BuildingID::getDwellingFromLevel(fireRow, 0)});
	EXPECT_GT(NK2AI::elementalNexusModeValue(*town, Mode::FIRE), NK2AI::elementalNexusModeValue(*town, Mode::RAINBOW));
	EXPECT_EQ(NK2AI::preferredElementalNexusMode(*town), Mode::FIRE);
	NK2AI::focusElementalNexuses(callback, PLAYER);
	EXPECT_EQ(client.requests, 1);
	EXPECT_EQ(town->elementalNexus.mode, Mode::FIRE);

	// Even if another mode becomes better the same week, no second (illegal) request is sent.
	const auto airRow = rowOf("core:airElemental");
	build(handler, town, {BuildingID::getDwellingFromLevel(airRow, 0), BuildingID::getDwellingFromLevel(airRow, 1)});
	NK2AI::focusElementalNexuses(callback, PLAYER);
	EXPECT_EQ(client.requests, 1);
	EXPECT_EQ(town->elementalNexus.mode, Mode::FIRE);
}
