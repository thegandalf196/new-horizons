/* Part of VCMI / New Horizons tests. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../mock/TinyMapGameTest.h"

#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/networkPacks/Component.h"

class DwellingPopupTest : public TinyMapGameTest
{
};

/// Several kinds of creatures wait in one dwelling, each in its own number.
TEST_F(DwellingPopupTest, EveryKindOfCreatureHasItsOwnNumber)
{
	const PlayerColor owner(0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(owner).randomTown({12, 12, 0}, owner)
		.dwelling({8, 8, 0}, MapObjectSubID(56), owner);
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
	CGDwelling * dwelling = nullptr;
	for(auto * candidate : findAll<CGDwelling>())
		if(candidate->ID == Obj::CREATURE_GENERATOR1) // a town is a dwelling too
			dwelling = candidate;
	ASSERT_NE(dwelling, nullptr);
	const CreatureID first(CreatureID::decode("core:airElemental"));
	const CreatureID second(CreatureID::decode("core:earthElemental"));
	dwelling->creatures = {{6, {first}}, {2, {second}}};

	const CGObjectInstance & object = *dwelling;
	const auto shown = object.getPopupComponents(owner);
	ASSERT_EQ(shown.size(), 2u);
	EXPECT_EQ(shown[0].subType.as<CreatureID>(), first);
	EXPECT_EQ(shown[0].value, 6);
	EXPECT_EQ(shown[1].subType.as<CreatureID>(), second);
	EXPECT_EQ(shown[1].value, 2);
}
