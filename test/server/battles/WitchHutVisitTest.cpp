/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/mapObjects/CRewardableObject.h"
#include "../../../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../../../lib/mapObjectConstructors/CObjectClassesHandler.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "../../../server/queries/CQuery.h"

using WitchHutVisitTest = HeroCommandFixture;

TEST_F(WitchHutVisitTest, EachWitchHutTeachesEachHeroOnceAfterAcceptance)
{
	startGame();
	const auto skill = SecondarySkill(SecondarySkill::decode("new-horizons:discipline"));
	ASSERT_TRUE(attackerSideHero->canLearnSkill(skill));
	ASSERT_TRUE(defenderSideHero->canLearnSkill(skill));
	const auto handler = LIBRARY->objtypeh->getHandlerFor(Obj::WITCH_HUT, MapObjectSubID(0));
	ASSERT_FALSE(handler->getTemplates().empty());
	auto makeHut = [&](int x)
	{
		auto hut = std::dynamic_pointer_cast<CRewardableObject>(handler->create(gameState().get(), handler->getTemplates().front()));
		hut->setAnchorPos({x, 14, 0});
		map()->generateUniqueInstanceName(hut.get());
		map()->addNewObject(hut);
		JsonNode chosenSkill(std::string("new-horizons:discipline"));
		chosenSkill.setModScope(GameConstants::NEW_HORIZONS_MOD_SCOPE);
		hut->configuration.presetVariable("secondarySkill", "gainedSkill", chosenSkill);
		hut->initObj(*gameHandler->randomizer);
		return hut;
	};
	auto first = makeHut(14);
	auto second = makeHut(20);
	auto offer = [&](const CRewardableObject & hut, CGHeroInstance * hero, int answer)
	{
		gameHandler->objectVisited(&hut, hero);
		auto query = gameHandler->queries->topQuery(hero->getOwner());
		ASSERT_TRUE(query);
		ASSERT_TRUE(gameHandler->queryReply(query->queryID, answer, hero->getOwner()));
	};
	offer(*first, attackerSideHero, 0);
	EXPECT_FALSE(first->wasVisited(attackerSideHero));
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(skill), MasteryLevel::NONE);
	offer(*first, attackerSideHero, 1);
	EXPECT_TRUE(first->wasVisited(attackerSideHero));
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(skill), MasteryLevel::BASIC);
	gameHandler->objectVisited(first.get(), attackerSideHero);
	EXPECT_FALSE(gameHandler->queries->topQuery(attackerSideHero->getOwner()));
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(skill), MasteryLevel::BASIC);
	offer(*first, defenderSideHero, 1);
	EXPECT_EQ(defenderSideHero->getSecSkillLevel(skill), MasteryLevel::BASIC);
	offer(*second, attackerSideHero, 1);
	EXPECT_EQ(attackerSideHero->getSecSkillLevel(skill), MasteryLevel::ADVANCED);
}
