/*
 * NewHorizonsTomeAITest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../../AI/Nullkiller2/AIUtility.h"
#include "../../lib/GameConstants.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"

namespace
{
struct TomeTestCase
{
	const char * artifact;
	const char * school;
	const char * skill;
};

bool hasNewHorizonsModule()
{
	return vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE);
}

}

class NewHorizonsTomeAITest : public HeroCommandFixture,
	public ::testing::WithParamInterface<TomeTestCase>
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!hasNewHorizonsModule())
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
};

TEST_P(NewHorizonsTomeAITest, TomeGrantsTheSpellsOfItsSchoolThatTheRankAllows)
{
	prepareCommands(true);
	const auto [artifact, schoolKey, skillKey] = GetParam();
	SCOPED_TRACE(artifact);
	const auto school = SpellSchool::fromSerializationKey(schoolKey);
	const SecondarySkill skill(SecondarySkill::decode(skillKey));
	ASSERT_TRUE(attackerSideHero->hasSpellbook());
	attackerSideHero->removeAllSpells();
	attackerSideHero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);

	const auto castable = [&]
	{
		std::set<SpellID> result;
		for(const auto spellID : LIBRARY->spellh->getDefaultAllowed())
			if(attackerSideHero->canCastThisSpell(spellID.toSpell()))
				result.insert(spellID);
		return result;
	};
	const auto before = castable();
	const ArtifactID tomeID(ArtifactID::decode(artifact));
	const auto * tome = gameState()->createArtifact(tomeID);
	ASSERT_NE(tome, nullptr);
	EXPECT_GT(NK2AI::getArtifactScoreForHero(attackerSideHero, tome), 0);
	giveArtifact(attackerSideHero, tomeID, ArtifactPosition::MISC1);
	int granted = 0;
	for(const auto spellID : castable())
	{
		if(before.contains(spellID))
			continue;
		SCOPED_TRACE(spellID.toSpell()->getJsonKey());
		++granted;
		EXPECT_TRUE(vstd::contains(attackerSideHero->getSpellSchools(spellID.toSpell()), school));
		EXPECT_TRUE(newHorizonsMagic::hasSchoolProficiency(attackerSideHero, spellID));
		EXPECT_FALSE(newHorizonsMagic::spellVariantBase(attackerSideHero->getMagicRules(), spellID) != spellID)
			<< "the Tome must not replace the perk that unlocks a variant";
		attackerSideHero->addSpellToSpellbook(spellID);
	}
	EXPECT_GT(granted, 2);

	attackerSideHero->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_GE(castable().size(), before.size() + granted);
}

INSTANTIATE_TEST_SUITE_P(AllTomes, NewHorizonsTomeAITest, ::testing::Values(
	TomeTestCase{"core:tomeOfAirMagic", "new-horizons:sorcery", "new-horizons:sorceryMagic"},
	TomeTestCase{"core:tomeOfFireMagic", "new-horizons:havoc", "new-horizons:havocMagic"},
	TomeTestCase{"core:tomeOfWaterMagic", "new-horizons:light", "new-horizons:lightMagic"},
	TomeTestCase{"core:tomeOfEarthMagic", "new-horizons:nature", "new-horizons:natureMagic"}));
