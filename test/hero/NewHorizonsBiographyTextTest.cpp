/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "StdInc.h"

#include "../../lib/entities/hero/NewHorizonsBiographyText.h"

TEST(NewHorizonsBiographyText, ReplacesEnglishClassTitlesAndPreservesPossessives)
{
	EXPECT_EQ(newHorizonsHeroes::inheritedBiographyText(
		"Ranger, Rangers. A Ranger's oath and the Rangers' hall. Ranger’s oath.", true, "english"),
		"Warden, Wardens. A Warden's oath and the Wardens' hall. Warden’s oath.");
}

TEST(NewHorizonsBiographyText, PreservesOtherWordsIdentifiersAndOccupations)
{
	const std::string text = "A ranger and rangers. Stranger, Rangerwood, Ranger2, core:ranger, "
		"hero_Ranger, Ranger_guard, Rangeré. Verdant Warden and Plague Warden.";
	EXPECT_EQ(newHorizonsHeroes::inheritedBiographyText(text, true, "english"), text);
}

TEST(NewHorizonsBiographyText, PreservesNonEnglishAndDisabledBiographies)
{
	const std::string text = "Ranger and Rangers.";
	EXPECT_EQ(newHorizonsHeroes::inheritedBiographyText(text, false, "english"), text);
	EXPECT_EQ(newHorizonsHeroes::inheritedBiographyText(text, true, "german"), text);
	EXPECT_EQ(newHorizonsHeroes::inheritedBiographyText(text, true, ""), text);
}

TEST(NewHorizonsBiographyText, RepeatedPresentationIsStable)
{
	const std::string text = newHorizonsHeroes::inheritedBiographyText("Ranger", true, "english");
	EXPECT_EQ(newHorizonsHeroes::inheritedBiographyText(text, true, "english"), "Warden");
	EXPECT_EQ(newHorizonsHeroes::inheritedBiographyText("", true, "english"), "");
}
