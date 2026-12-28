/*
 * LadyHortenillaTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../mock/TinyMapGameTest.h"
#include "../serializer/UndeadArmyMarks.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/GameSettings.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
class LadyHortenillaTest : public TinyMapGameTest
{
protected:
	CGHeroInstance * lady = nullptr;

	void SetUp() override
	{
		VCMI_TEST_REQUIRE_ORIGINAL_DATA();
		TinyMapGameTest::SetUp();
	}
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		const auto set = [loaded](EGameSettings setting, const char * file)
		{
			JsonNode rules(JsonPath::builtin(file));
			rules.setOverrideFlag(true);
			loaded->overrideGameSetting(setting, rules);
		};
		set(EGameSettings::HEROES_NEW_HORIZONS, "config/newHorizonsHeroes");
		set(EGameSettings::HEROES_NEW_HORIZONS_PERKS, "config/newHorizonsPerks");
		set(EGameSettings::MAGIC_NEW_HORIZONS, "config/newHorizonsMagic");
	}
	void begin()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:sirMullich")), PlayerColor(0))
			.hero({29, 29, 0}, HeroTypeID(0), PlayerColor(1));
		startWithMap(std::move(builder));
		lady = findHeroAt({5, 5, 0});
		ASSERT_NE(lady, nullptr);
		lady->clearSlots();
		lady->setCreature(SlotID(0), CreatureID(CreatureID::decode("core:pikeman")), 10);
		lady->setCreature(SlotID(1), CreatureID::AIR_ELEMENTAL, 3);
	}
	void setLevel(int level)
	{
		lady->level = level;
		lady->nodeHasChanged();
	}
	static int speedGain(const CGHeroInstance & hero, SlotID slot)
	{
		return hero.getStack(slot).valOfBonuses(Selector::type()(BonusType::STACKS_SPEED)
			.And(Selector::sourceTypeSel(BonusSource::HERO_SPECIAL)));
	}
};
}

TEST_F(LadyHortenillaTest, KnightWithHerSkillsPerkAndTexts)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * type = lady->getHeroType();
	EXPECT_EQ(type->getNameTranslated(), "Lady Hortenilla");
	EXPECT_EQ(LIBRARY->generaltexth->translate(lady->getNameTextID()), "Lady Hortenilla");
	EXPECT_EQ(type->heroClass->getJsonKey(), "core:knight");
	EXPECT_EQ(type->gender, EHeroGender::FEMALE);
	EXPECT_EQ(type->imageIndex, 144);
	EXPECT_TRUE(type->getBiographyTranslated().starts_with("A veteran of countless campaigns"));
	EXPECT_EQ(lady->getSpecialtyPresentation().name, "Always in a hurry");

	const SecondarySkill arms(SecondarySkill::decode("new-horizons:divineMandate"));
	const SecondarySkill discipline(SecondarySkill::decode("new-horizons:discipline"));
	EXPECT_EQ(arms.toEntity(LIBRARY)->getNameTranslated(), "Consecrated Arms");
	EXPECT_EQ(discipline.toEntity(LIBRARY)->getNameTranslated(), "Discipline");
	EXPECT_EQ(lady->getSecSkillLevel(arms), 1);
	EXPECT_EQ(lady->getSecSkillLevel(discipline), 1);
	EXPECT_TRUE(lady->getPerkState().hasSelection("new-horizons:discipline", "new-horizons:discipline.inspirationalLeader"));
}

TEST_F(LadyHortenillaTest, EveryCreatureGainsSpeedAtEveryEighthLevel)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	for(const auto & [level, speed] : std::map<int, int>{{1, 1}, {7, 1}, {8, 2}, {15, 2}, {16, 3}, {24, 4}})
	{
		SCOPED_TRACE(level);
		setLevel(level);
		EXPECT_EQ(speedGain(*lady, SlotID(0)), speed);
		EXPECT_EQ(speedGain(*lady, SlotID(1)), speed);
		for(const auto slot : {SlotID(0), SlotID(1)})
			EXPECT_EQ(lady->getStack(slot).getInitiative(), lady->getStack(slot).getCreature()->getBaseInitiative());
		EXPECT_EQ(lady->getSpecialtyDescriptionTranslated(),
			"All creatures in Lady Hortenilla's army have +1 Speed, and +1 more at every 8th hero level. Currently +"
				+ std::to_string(speed) + ".");
	}
}

TEST_F(LadyHortenillaTest, OlderSaveReplacesTheFixedSpeed)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	setLevel(8);
	const auto speedRows = Selector::type()(BonusType::STACKS_SPEED).And(Selector::sourceTypeSel(BonusSource::HERO_SPECIAL));
	lady->removeBonuses(speedRows);
	lady->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_SPEED,
		BonusSource::HERO_SPECIAL, 2, BonusSourceID(lady->getHeroTypeID())));
	lady->gender = EHeroGender::MALE;
	setLevel(16);
	ASSERT_EQ(speedGain(*lady, SlotID(0)), 2);

	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	const auto * decoded = restored.getHero(lady->id);
	ASSERT_NE(decoded, nullptr);
	EXPECT_EQ(speedGain(*decoded, SlotID(0)), 3);
	EXPECT_EQ(decoded->gender, EHeroGender::FEMALE);

	CGameState again;
	again.preInit(LIBRARY);
	again.loadFromMemory(restored.saveToMemory());
	EXPECT_EQ(speedGain(*again.getHero(lady->id), SlotID(0)), 3);
}

TEST_F(LadyHortenillaTest, SavesGiveEveryCreatureItsOwnInitiative)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	setLevel(16);
	historicalWorldTest::dropUndeadArmyMarks(*gameState());
	// Saves hold no Initiative of creatures, so one from before the rule loads by it as well.
	for(const auto version : {ESerializationVersion::NEW_HORIZONS_TOURNAMENT, ESerializationVersion::CURRENT})
	{
		SCOPED_TRACE(static_cast<int>(version));
		CMemorySerializer memory;
		memory.oser.version = version;
		memory.oser & *gameState();
		CGameState restored;
		restored.preInit(LIBRARY);
		restored.loadReplaySnapshot(ReplayPayload{memory.extractBuffer(), version});
		const auto * loaded = restored.getHero(lady->id);
		ASSERT_NE(loaded, nullptr);
		for(const auto slot : {SlotID(0), SlotID(1)})
		{
			const auto & stack = loaded->getStack(slot);
			EXPECT_EQ(stack.getInitiative(), stack.getCreature()->getBaseInitiative());
			EXPECT_EQ(stack.getMovementRange(), stack.getCreature()->getBaseSpeed() + 3);
		}
		EXPECT_EQ(loaded->getStack(SlotID(0)).getInitiative(), 4) << "the copy of a Pikeman's Speed";
		EXPECT_EQ(loaded->getStack(SlotID(1)).getInitiative(), 14) << "authored for the Air Elemental";
	}
}
