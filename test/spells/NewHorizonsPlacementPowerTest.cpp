/* NewHorizonsPlacementPowerTest.cpp, part of VCMI / New Horizons; GPL v2.0 or later. */
#include "StdInc.h"
#include "../../lib/spells/NewHorizonsPlacementPower.h"
#include "../../lib/json/JsonNode.h"
TEST(PlacementPower, WholePoolPerksRetainSeparateFloorsAndActualFootprint)
{
	EXPECT_EQ(newHorizonsMagic::verdantPrisonHitPoints(1,10000,0,true),228);
	JsonNode golems;
	golems["baseHealth"].Integer()=40;golems["healthPerSpellPower"].Integer()=20;golems["healthPerHex"].Integer()=25;
	EXPECT_EQ(newHorizonsMagic::transfigureHitPoints(golems,1,10000,0,1,true),82);
	EXPECT_EQ(newHorizonsMagic::transfigureHitPoints(golems,1,10000,0,2,true),113);
	EXPECT_EQ(newHorizonsMagic::transfigureHitPoints(golems,160,13000,0,3,false),323);
}
TEST(PlacementPower, EarthquakeUsesLoadedProfileAndSeparateSectionCoefficient)
{
	JsonNode profile;
	profile["baseSections"].Integer()=2;profile["maxSections"].Integer()=4;profile["powerPerSection"].Integer()=4;
	profile["baseDamage"].Integer()=30;profile["powerNumerator"].Integer()=16;profile["powerDivisor"].Integer()=1;
	EXPECT_EQ(newHorizonsMagic::earthquakeSectionCount(profile,79,10000,0),2);
	EXPECT_EQ(newHorizonsMagic::earthquakeSectionCount(profile,80,10000,0),3);
	EXPECT_EQ(newHorizonsMagic::earthquakeRawDamage(profile,1,10000,0),30);
	EXPECT_EQ(newHorizonsMagic::earthquakeStructuralDamage(101,true),126);
}
