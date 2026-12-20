/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Elandris's Connoisseur of Ancient Tomes and the monthly House of Wisdom refresh.
#include "StdInc.h"
#include "RevisedEstatesFixture.h"
#include "../../client/windows/HeroSpecialtyPresentation.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../../lib/mapObjects/CGMarket.h"
#include "../../lib/mapObjects/HouseOfWisdomStock.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/artifact/CArtHandler.h"
#include "../../lib/entities/building/CBuilding.h"

// The tests live in the fixture namespace instead of importing it with a using-directive,
// which would make its PLAYER and creature() ambiguous in a shared Unity batch.
namespace estatesTest
{
namespace
{
const std::string SPECIALTY_TEXT = "Purchases spell scrolls at the House of Wisdom at a 30% discount, increased by "
	"2 percentage points per hero level, up to 90%.";

class HouseOfWisdomConnoisseurTest : public RevisedFixture
{
protected:
	CGHeroInstance * elandris = nullptr;
	CGHeroInstance * other = nullptr;
	CGTownInstance * house = nullptr;
	CGTownInstance * secondHouse = nullptr;
	int weeksPerMonth = 4;

	void mapLoaded(CMap * loaded) override
	{
		RevisedFixture::mapLoaded(loaded);
		JsonNode weeks;
		weeks.Integer() = weeksPerMonth;
		loaded->overrideGameSetting(EGameSettings::GENERAL_WEEKS_PER_MONTH, weeks);
	}

	void startHouses()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PLAYER).playerActive(PlayerColor(1))
			.town({7, 7, 0}, FactionID::CONFLUX, PLAYER).townGarrison({})
			.town({17, 7, 0}, FactionID::CONFLUX, PLAYER).townGarrison({})
			.town({27, 7, 0}, FactionID::CASTLE, PlayerColor(1)).townGarrison({})
			.hero({30, 30, 0}, HeroTypeID(HeroTypeID::decode("core:gelare")), PLAYER).heroGarrison({{creature("core:pixie"), 1}})
			.hero({30, 26, 0}, HeroTypeID(0), PLAYER).heroGarrison({{creature("core:pikeman"), 1}});
		startWithMap(std::move(builder));
		elandris = findHeroAt({30, 30, 0});
		other = findHeroAt({30, 26, 0});
		house = expectAt<CGTownInstance>({7, 7, 0});
		secondHouse = expectAt<CGTownInstance>({17, 7, 0});
		ASSERT_TRUE(elandris && other && house && secondHouse);
		for(auto * town : {house, secondHouse})
		{
			ASSERT_EQ(town->getHouseOfWisdomScrolls().size(), newHorizonsHouseOfWisdom::INITIAL_STOCK_SIZE);
			EXPECT_EQ(town->getHouseOfWisdomRefreshMonth(), 1);
			town->addBuilding(BuildingID::SPECIAL_2);
			ASSERT_TRUE(newHorizonsHouseOfWisdom::active(town, gameState()->getMagicRules()));
		}
	}

	SpellID offered(const CGTownInstance * town, size_t index = 0) const
	{
		return town->availableItemsIds(EMarketMode::RESOURCE_SKILL).at(index).as<SpellID>();
	}

	static TResource gold(const ResourceSet & cost) { return cost[EGameResID::GOLD]; }

	void expectFreshStock(const CGTownInstance * town) const
	{
		const auto & stock = town->getHouseOfWisdomScrolls();
		EXPECT_EQ(stock.size(), newHorizonsHouseOfWisdom::INITIAL_STOCK_SIZE);
		EXPECT_EQ(std::set<SpellID>(stock.begin(), stock.end()).size(), stock.size());
		for(const auto spell : stock)
			EXPECT_TRUE(newHorizonsHouseOfWisdom::candidate(gameState()->getMagicRules(), spell, *gameState()));
	}

	/// Advances the server to the given day, which must not be before the current one.
	void advanceTo(CGameHandler & handler, int day)
	{
		ASSERT_LE(static_cast<int>(gameState()->day), day - 1);
		gameState()->day = day - 1;
		handler.onNewTurn();
		ASSERT_EQ(static_cast<int>(gameState()->day), day);
	}
};
}

TEST_F(HouseOfWisdomConnoisseurTest, ElandrisNameBiographyAndSpecialtyTextFollowTheRedesign)
{
	ASSERT_NO_FATAL_FAILURE(startHouses());
	const auto * type = elandris->getHeroType();
	EXPECT_EQ(type->getJsonKey(), "core:gelare");
	EXPECT_EQ(type->getNameTranslated(), "Elandris");
	EXPECT_EQ(type->getBiographyTranslated().rfind("For centuries, Elandris wandered Enroth", 0), 0u);
	elandris->level = 10;
	const auto metadata = elandris->getSpecialtyPresentation();
	EXPECT_EQ(metadata.name, "Connoisseur of Ancient Tomes");
	EXPECT_EQ(metadata.summary, SPECIALTY_TEXT);
	EXPECT_EQ(metadata.description, SPECIALTY_TEXT + " At level 10 the discount is 50%.");
	EXPECT_EQ(metadata.artwork, "newHorizons/heroSpecialties/ElandrisAncientTomes");
	// The hero window and its tooltip use the spec text; details add the current value.
	const auto view = heroSpecialtyPresentation(*elandris);
	EXPECT_EQ(view.name, "Connoisseur of Ancient Tomes");
	EXPECT_EQ(view.description, SPECIALTY_TEXT);
	EXPECT_EQ(view.details, metadata.description);
	if(view.artwork) // The packed D2 icon; a pack without it shows the stock frame, never a missing image.
		EXPECT_EQ(*view.artwork, metadata.artwork);
	else
	{
		EXPECT_EQ(view.animation().getOriginalName(), "UN44");
		EXPECT_EQ(view.animation(true).getOriginalName(), "UN32");
		EXPECT_EQ(view.frame(), static_cast<size_t>(type->imageIndex));
	}
	// The retired +350 Gold specialty income is gone.
	const auto specialtyGold = Selector::typeSubtype(BonusType::GENERATE_RESOURCE, BonusSubtypeID(GameResID(GameResID::GOLD)))
		.And(Selector::sourceTypeSel(BonusSource::HERO_SPECIAL));
	EXPECT_EQ(elandris->valOfBonuses(specialtyGold), 0);
}

TEST_F(HouseOfWisdomConnoisseurTest, DiscountScalesTwoPointsPerLevelAndCapsAtNinetyPercent)
{
	ASSERT_NO_FATAL_FAILURE(startHouses());
	const auto spell = offered(house);
	const auto base = gold(newHorizonsHouseOfWisdom::price(spell));
	for(const auto [level, percent] : std::vector<std::pair<int, int>>{{1, 32}, {10, 50}, {30, 90}, {40, 90}})
	{
		SCOPED_TRACE(level);
		elandris->level = level;
		EXPECT_EQ(newHorizonsHeroes::ancientTomesDiscountPercent(elandris), percent);
		const auto quote = newHorizonsHouseOfWisdom::scrollQuote(spell, elandris);
		EXPECT_EQ(gold(quote.cost), base * (100 - percent) / 100);
		EXPECT_FALSE(quote.usesHoarder);
	}
	EXPECT_EQ(newHorizonsHouseOfWisdom::discountedGold(1000, 32), 680);
	EXPECT_EQ(newHorizonsHouseOfWisdom::discountedGold(1000, 95), 100);
	EXPECT_EQ(newHorizonsHouseOfWisdom::discountedGold(999, 50), 500); // The discount rounds down.
	EXPECT_EQ(newHorizonsHouseOfWisdom::discountedGold(1000, -5), 1000);
}

TEST_F(HouseOfWisdomConnoisseurTest, ServerChargesTheSharedQuoteAndRejectsAnythingLess)
{
	ASSERT_NO_FATAL_FAILURE(startHouses());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	elandris->level = 10;
	const auto spell = offered(house);
	const auto full = newHorizonsHouseOfWisdom::price(spell);
	const auto quote = newHorizonsHouseOfWisdom::scrollQuote(spell, elandris);
	ASSERT_EQ(gold(quote.cost), gold(full) / 2);

	// One Gold short of the discounted price: rejected, nothing changes.
	auto shortFunds = quote.cost;
	--shortFunds[EGameResID::GOLD];
	setResources(handler, shortFunds);
	const auto stock = house->getHouseOfWisdomScrolls();
	EXPECT_FALSE(handler.buyHouseOfWisdomScroll(house, elandris, spell));
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, shortFunds);
	EXPECT_EQ(house->getHouseOfWisdomScrolls(), stock);
	EXPECT_FALSE(elandris->hasScroll(spell, false));

	// Another hero cannot buy at Elandris's price.
	setResources(handler, quote.cost);
	EXPECT_EQ(newHorizonsHouseOfWisdom::scrollQuote(spell, other).cost, full);
	EXPECT_FALSE(handler.buyHouseOfWisdomScroll(house, other, spell));
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, quote.cost);

	// Exactly the discounted price: accepted and charged exactly that.
	ASSERT_TRUE(handler.buyHouseOfWisdomScroll(house, elandris, spell));
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->resources.empty());
	EXPECT_TRUE(elandris->hasScroll(spell, false));
	EXPECT_EQ(house->getHouseOfWisdomScrolls().size(), stock.size() - 1);

	// Another hero pays the full price.
	const auto next = offered(house);
	setResources(handler, newHorizonsHouseOfWisdom::price(next));
	ASSERT_TRUE(handler.buyHouseOfWisdomScroll(house, other, next));
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->resources.empty());
}

TEST_F(HouseOfWisdomConnoisseurTest, OtherMarketsAndOtherCostsIgnoreTheDiscount)
{
	ASSERT_NO_FATAL_FAILURE(startHouses());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	elandris->level = 30;
	ResourceSet book;
	book[EGameResID::GOLD] = GameConstants::SPELLBOOK_GOLD_COST;
	// Spellbooks, war machines and the Artifact Merchants use the Estates quote only.
	EXPECT_EQ(newHorizonsEstates::artifactPurchaseQuote(book, elandris).cost, book);

	ArtifactID merchantArtifact = ArtifactID::NONE;
	for(const auto & artifact : LIBRARY->arth->objects)
		if(artifact && artifact->isTradable() && artifact->getPrice() > 0 && !artifact->isCombined()
			&& artifact->canBePutAt(elandris, ArtifactUtils::getArtAnyPosition(elandris, artifact->getId())))
		{
			merchantArtifact = artifact->getId();
			break;
		}
	ASSERT_TRUE(merchantArtifact.hasValue());
	gameState()->getMap().townMerchantArtifacts = {merchantArtifact};
	int merchantGold = 0;
	int units = 0;
	ASSERT_TRUE(house->getOffer(GameResID(EGameResID::GOLD).getNum(), merchantArtifact.getNum(), merchantGold, units,
		EMarketMode::RESOURCE_ARTIFACT));
	ResourceSet almost;
	almost[EGameResID::GOLD] = merchantGold - 1;
	setResources(handler, almost);
	EXPECT_FALSE(handler.buyArtifact(house, elandris, GameResID(EGameResID::GOLD), merchantArtifact));
	almost[EGameResID::GOLD] = merchantGold;
	setResources(handler, almost);
	ASSERT_TRUE(handler.buyArtifact(house, elandris, GameResID(EGameResID::GOLD), merchantArtifact));
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->resources.empty());

	// Mage Guild construction keeps its authored cost.
	const auto guild = house->getTown()->buildings.at(BuildingID::MAGES_GUILD_1)->resources;
	EXPECT_EQ(house->getBuildingCost(BuildingID::MAGES_GUILD_1), guild);
}

TEST_F(HouseOfWisdomConnoisseurTest, HoarderAndTheConnoisseurNeverStack)
{
	ASSERT_NO_FATAL_FAILURE(startHouses());
	ASSERT_NO_FATAL_FAILURE(select(elandris, "taxCollector", "hoarder"));
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto spell = offered(house);
	const auto base = gold(newHorizonsHouseOfWisdom::price(spell));

	// Level 1: Hoarder's half price is cheaper than 32% off, so Hoarder alone applies.
	elandris->level = 1;
	auto quote = newHorizonsHouseOfWisdom::scrollQuote(spell, elandris);
	EXPECT_EQ(gold(quote.cost), base / 2 + base % 2);
	EXPECT_TRUE(quote.usesHoarder);
	// Level 10: 50% equals Hoarder; the Connoisseur price applies and Hoarder is kept.
	elandris->level = 10;
	quote = newHorizonsHouseOfWisdom::scrollQuote(spell, elandris);
	EXPECT_EQ(gold(quote.cost), base / 2);
	EXPECT_FALSE(quote.usesHoarder);
	// Level 40: 90% off, never 95% (no multiplication with Hoarder).
	elandris->level = 40;
	quote = newHorizonsHouseOfWisdom::scrollQuote(spell, elandris);
	EXPECT_EQ(gold(quote.cost), base / 10);
	EXPECT_FALSE(quote.usesHoarder);
	setResources(handler, quote.cost);
	ASSERT_TRUE(handler.buyHouseOfWisdomScroll(house, elandris, spell));
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->resources.empty());
	EXPECT_EQ(elandris->getNewHorizonsHoarderLastWeek(), -1); // Hoarder was not spent.

	// At level 1 the server spends Hoarder; the same week's next scroll gets 32% off.
	elandris->level = 1;
	const auto second = offered(house);
	quote = newHorizonsHouseOfWisdom::scrollQuote(second, elandris);
	ASSERT_TRUE(quote.usesHoarder);
	setResources(handler, quote.cost);
	ASSERT_TRUE(handler.buyHouseOfWisdomScroll(house, elandris, second));
	EXPECT_EQ(elandris->getNewHorizonsHoarderLastWeek(), quote.week);
	const auto third = offered(house);
	const auto thirdBase = gold(newHorizonsHouseOfWisdom::price(third));
	EXPECT_EQ(gold(newHorizonsHouseOfWisdom::scrollQuote(third, elandris).cost), thirdBase * 68 / 100);
}

TEST_F(HouseOfWisdomConnoisseurTest, MonthStartReplacesEveryHouseStockIndependently)
{
	ASSERT_NO_FATAL_FAILURE(startHouses());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const int month = gameState()->getCalendar().getDaysInMonth();
	ASSERT_EQ(month, 28);
	const auto spell = offered(house);
	setResources(handler, newHorizonsHouseOfWisdom::price(spell));
	ASSERT_TRUE(handler.buyHouseOfWisdomScroll(house, other, spell));
	const auto bought = house->getHouseOfWisdomScrolls();
	const auto untouched = secondHouse->getHouseOfWisdomScrolls();
	ASSERT_EQ(bought.size(), 5u);

	// No refresh before the month ends: a bought scroll stays gone.
	advanceTo(handler, month);
	EXPECT_EQ(house->getHouseOfWisdomScrolls(), bought);
	EXPECT_EQ(secondHouse->getHouseOfWisdomScrolls(), untouched);

	advanceTo(handler, month + 1);
	for(const auto * town : {house, secondHouse})
	{
		SCOPED_TRACE(town->id.getNum());
		expectFreshStock(town);
		EXPECT_EQ(town->getHouseOfWisdomRefreshMonth(), 2);
	}
	EXPECT_NE(house->getHouseOfWisdomScrolls(), secondHouse->getHouseOfWisdomScrolls());

	// A repeated new-turn call on the same day never refreshes twice.
	const auto refreshed = house->getHouseOfWisdomScrolls();
	house->newTurn(handler, *handler.randomizer);
	EXPECT_EQ(house->getHouseOfWisdomScrolls(), refreshed);
	advanceTo(handler, month + 2);
	EXPECT_EQ(house->getHouseOfWisdomScrolls(), refreshed);
}

TEST_F(HouseOfWisdomConnoisseurTest, StoreOpeningOwnerChangeAndReloadDoNotRefresh)
{
	ASSERT_NO_FATAL_FAILURE(startHouses());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const int month = gameState()->getCalendar().getDaysInMonth();
	advanceTo(handler, month + 1);
	const auto stock = house->getHouseOfWisdomScrolls();
	const auto spell = offered(house);
	setResources(handler, newHorizonsHouseOfWisdom::price(spell));
	ASSERT_TRUE(handler.buyHouseOfWisdomScroll(house, other, spell));
	const auto afterPurchase = house->getHouseOfWisdomScrolls();
	ASSERT_EQ(afterPurchase.size(), stock.size() - 1);

	// Reading the storefront and its quotes is read-only.
	for(int read = 0; read < 3; ++read)
		for(const auto & offer : house->availableItemsIds(EMarketMode::RESOURCE_SKILL))
			(void)newHorizonsHouseOfWisdom::scrollQuote(offer.as<SpellID>(), elandris);
	EXPECT_EQ(house->getHouseOfWisdomScrolls(), afterPurchase);

	handler.setOwner(house, PlayerColor(1));
	EXPECT_EQ(house->getHouseOfWisdomScrolls(), afterPurchase);
	EXPECT_EQ(house->getHouseOfWisdomRefreshMonth(), 2);

	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	const auto * reloaded = restored.getTown(house->id);
	ASSERT_NE(reloaded, nullptr);
	EXPECT_EQ(reloaded->getHouseOfWisdomScrolls(), afterPurchase);
	EXPECT_EQ(reloaded->getHouseOfWisdomRefreshMonth(), 2);
	EXPECT_FALSE(newHorizonsHouseOfWisdom::refreshDue(reloaded->getHouseOfWisdomRefreshMonth(), restored.getCalendar()));
}

TEST_F(HouseOfWisdomConnoisseurTest, RefreshFollowsTheCalendarSettingsAndOlderSavesWaitForTheNextMonth)
{
	weeksPerMonth = 2;
	ASSERT_NO_FATAL_FAILURE(startHouses());
	const auto & settings = gameState()->getSettings();
	const int month = gameState()->getCalendar().getDaysInMonth();
	ASSERT_EQ(month, 14);
	// An older save loads with month 0: no refresh mid-month, then one at the next month start.
	EXPECT_FALSE(newHorizonsHouseOfWisdom::refreshDue(0, Calendar(settings, 5)));
	EXPECT_TRUE(newHorizonsHouseOfWisdom::refreshDue(0, Calendar(settings, month + 1)));
	EXPECT_FALSE(newHorizonsHouseOfWisdom::refreshDue(2, Calendar(settings, month + 1)));
	EXPECT_TRUE(newHorizonsHouseOfWisdom::refreshDue(2, Calendar(settings, 2 * month + 1)));

	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto initial = house->getHouseOfWisdomScrolls();
	advanceTo(handler, month);
	EXPECT_EQ(house->getHouseOfWisdomScrolls(), initial);
	EXPECT_EQ(house->getHouseOfWisdomRefreshMonth(), 1);
	advanceTo(handler, month + 1);
	EXPECT_EQ(house->getHouseOfWisdomRefreshMonth(), 2);
	expectFreshStock(house);
}
} // namespace estatesTest
