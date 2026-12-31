/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"

#include <vcmi/spells/Spell.h>

#include "../../lib/GameLibrary.h"
#include "../../lib/entities/artifact/ArtifactPopupText.h"
#include "../../lib/entities/artifact/CArtHandler.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/modding/ModScope.h"

namespace test
{
class ArtifactPopupTextTest : public vcmiTestData::OriginalDataTest
{
protected:
	static const CArtifact & item(const std::string & name)
	{
		const auto index = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "artifact", name);
		EXPECT_TRUE(index.has_value()) << name;
		return *ArtifactID(index.value_or(0)).toArtifact();
	}

	static std::vector<std::string> lines(const std::string & text)
	{
		std::vector<std::string> result;
		boost::split(result, text, boost::is_any_of("\n"));
		return result;
	}
};

TEST_F(ArtifactPopupTextTest, EveryArtifactShowsItsNameOnceAndItsSlot)
{
	size_t checked = 0;
	for(const auto & artifact : LIBRARY->arth->objects)
	{
		if(!artifact || artifact->getNameTranslated().empty())
			continue;
		++checked;
		SCOPED_TRACE(artifact->getJsonKey());
		const std::string slots = artifactPopupText::slotNames(*artifact);
		EXPECT_FALSE(slots.empty());
		EXPECT_EQ(slots.find("artifact.slot"), std::string::npos) << slots;

		const auto shown = lines(artifactPopupText::describe(*artifact));
		ASSERT_GE(shown.size(), 2U);
		EXPECT_EQ(shown[0], "{" + artifact->getNameTranslated() + "}");
		EXPECT_EQ(shown[1], "{#A9A9A9|" + slots + "}");
		if(shown.size() > 2)
		{
			ASSERT_GE(shown.size(), 4U);
			EXPECT_TRUE(shown[2].empty());
			EXPECT_FALSE(shown[3].empty());
			EXPECT_FALSE(shown[3].front() == '{' && shown[3].find_last_not_of(" \r") == shown[3].find('}')) << "a second title: " << shown[3];
		}
	}
	EXPECT_GT(checked, 250U);
}

TEST_F(ArtifactPopupTextTest, SlotsAreThoseThatTheGameFills)
{
	EXPECT_EQ(artifactPopupText::slotNames(item("core:centaurAxe")), "Right Hand");
	EXPECT_EQ(artifactPopupText::slotNames(item("core:ringOfVitality")), "Ring");
	EXPECT_EQ(artifactPopupText::slotNames(item("core:spellBook")), "Spellbook");
	EXPECT_EQ(artifactPopupText::slotNames(item("core:catapult")), "War Machine");
	EXPECT_EQ(artifactPopupText::slotNames(item("core:spellScroll")), "Miscellaneous");
	EXPECT_EQ(artifactPopupText::slotNames(item("core:angelicAlliance")), "Right Hand");
	EXPECT_EQ(artifactPopupText::slotNames(item("core:grail")), "Backpack");
	EXPECT_EQ(artifactPopupText::slotNames(item("new-horizons:heartwoodBow")), "Both Hands");
	EXPECT_EQ(artifactPopupText::slotNames(item("new-horizons:tomeOfChaos")), "Miscellaneous");
}

TEST_F(ArtifactPopupTextTest, OnlyATitleLineIsLeftOut)
{
	const auto & axe = item("core:centaurAxe");
	const std::string header = artifactPopupText::withHeader(axe, "");
	EXPECT_EQ(artifactPopupText::withHeader(axe, "{Another title}\n\nThe text."), header + "\n\nThe text.");
	EXPECT_EQ(artifactPopupText::withHeader(axe, "{Another title}\r\n\r\nThe text."), header + "\n\nThe text.");
	EXPECT_EQ(artifactPopupText::withHeader(axe, "{Golden} words."), header + "\n\n{Golden} words.");
	EXPECT_EQ(artifactPopupText::withHeader(axe, "{Another title}"), header);
}

TEST_F(ArtifactPopupTextTest, AScrollNamesItsSpellOnlyWhenItIsGiven)
{
	const auto & scroll = item("core:spellScroll");
	const std::string spell = SpellID(SpellID::FIREBALL).toEntity(LIBRARY)->getNameTranslated();
	const std::string known = artifactPopupText::describe(scroll, SpellID::FIREBALL);
	const std::string unknown = artifactPopupText::describe(scroll);
	EXPECT_NE(known.find(spell), std::string::npos);
	EXPECT_EQ(unknown.find(spell), std::string::npos);
	EXPECT_EQ(unknown.find("[spell name]"), std::string::npos);
}
}
