/* Part of VCMI engine; GNU General Public License v2.0 or later; see license.txt */
// Domestication, a Basic perk of Handling of Hazardous Beasts: Fortress creatures recruited into
// the hero's army cost 10% less Gold, counted over the kingdom's own cumulative ledger slot.
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "RevisedEstatesFixture.h"
#include "../../lib/mapObjects/EstatesRecruitmentQuote.h"

namespace estatesTest
{
namespace
{
const std::string BEASTS = "new-horizons:bulwarkOfTheMire";

class NewHorizonsDomesticationTest : public estatesTest::RevisedFixture
{
protected:
	NewHorizonsDomesticationTest() { estatesPolicyVersion = 3; }

	void domesticate(CGHeroInstance * hero)
	{
		hero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		hero->applyPerkSelection({BEASTS, BEASTS + ".domestication"});
	}
};
}

TEST_F(NewHorizonsDomesticationTest, FortressRecruitsCostATenthLessGoldOneAtATimeAsTogether)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_NO_FATAL_FAILURE(domesticate(first));
	town->setVisitingHero(first);
	const auto basilisk = creature("core:basilisk");
	const auto pikeman = creature("core:pikeman");
	town->creatures = {{100, {basilisk}}, {100, {pikeman}}};
	const auto price = town->getRecruitmentCost(basilisk)[EGameResID::GOLD];
	ASSERT_EQ(price, 325);
	EXPECT_EQ(town->getTotalRecruitmentCost(pikeman, 2, first), town->getRecruitmentCost(pikeman) * 2)
		<< "other factions pay in full";
	EXPECT_EQ(town->getTotalRecruitmentCost(basilisk, 2, second), town->getRecruitmentCost(basilisk) * 2)
		<< "a hero without Domestication pays in full";
	const auto together = town->getTotalRecruitmentCost(basilisk, 2, first);
	EXPECT_EQ(together[EGameResID::GOLD], 585);

	// What the recruitment window and the AI project for a basket matches what the server charges.
	newHorizonsEstates::RecruitmentQuoteCursor cursor(first);
	ResourceSet projected;
	for(int i = 0; i < 2; ++i)
	{
		ASSERT_TRUE(newHorizonsEstates::usesRecruitmentLedger(first, basilisk));
		projected += town->getTotalRecruitmentCost(basilisk, 1, first, &cursor.current());
		cursor.accept(newHorizonsEstates::quoteFor(town->getRecruitmentCost(basilisk), 1, cursor.current(), first, basilisk));
	}
	EXPECT_EQ(projected, together);

	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	setResources(handler, together);
	ASSERT_TRUE(handler.recruitCreatures(town->id, first->id, basilisk, 1, 0, PLAYER));
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources[EGameResID::GOLD], 292);
	ASSERT_TRUE(handler.recruitCreatures(town->id, first->id, basilisk, 1, 0, PLAYER));
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->resources.empty());
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->estates.recruitmentBaseCost[newHorizonsEstates::DOMESTICATION_GOLD], 650);
}

TEST_F(NewHorizonsDomesticationTest, DomesticationAddsToConscriptionAndTheTownDiscountComesAfter)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_NO_FATAL_FAILURE(select(first, "taxCollector", "conscription"));
	ASSERT_NO_FATAL_FAILURE(domesticate(first));
	town->setVisitingHero(first);
	const auto gnoll = creature("core:gnoll");
	town->creatures = {{100, {gnoll}}};
	const auto price = town->getRecruitmentCost(gnoll)[EGameResID::GOLD];
	ASSERT_TRUE(newHorizonsEstates::usesConscriptionLedger(first, gnoll));
	ASSERT_TRUE(newHorizonsEstates::recruitmentSpecialtyDiscount(first, gnoll).domestication);
	// Each discount takes a tenth of the cumulative Gold.
	EXPECT_EQ(town->getTotalRecruitmentCost(gnoll, 10, first)[EGameResID::GOLD], price * 10 * 8 / 10);
}
}
