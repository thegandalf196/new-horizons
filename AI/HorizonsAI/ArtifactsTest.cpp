/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "Artifacts.h"
#include "SystemsFixture.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/mapObjects/ItemDay.h"
#include "../../lib/mapping/CMap.h"

/// Two heroes side by side with nothing on them.
class HorizonsArtifacts : public horizonsSystems::Fixture
{
protected:
	std::shared_ptr<CCallback> cb;
	CGHeroInstance * wearer = nullptr;
	CGHeroInstance * other = nullptr;

	void SetUp() override
	{
		Fixture::SetUp();
		if(IsSkipped() || HasFatalFailure())
			return;
		cb = play(realm().hero({14, 14, 0}, HeroTypeID(1), owner).heroGarrison({{CreatureID::ARCHER, 1}}));
		wearer = findHeroAt({12, 14, 0});
		other = findHeroAt({14, 14, 0});
		ASSERT_TRUE(wearer && other);
		for(auto * hero : {wearer, other})
		{
			while(!hero->artifactsInBackpack.empty())
				hero->removeArtifact(ArtifactPosition(ArtifactPosition::BACKPACK_START));
			for(const auto slot : ArtifactUtils::commonWornSlots())
				if(hero->getArt(slot))
					hero->removeArtifact(slot);
		}
	}

	static ArtifactID named(const std::string & name)
	{
		return ArtifactID(ArtifactID::decode("core:" + name));
	}

	static std::vector<ArtifactID> partsOf(ArtifactID combination)
	{
		std::vector<ArtifactID> result;
		for(const auto * part : combination.toArtifact()->getConstituents())
			result.push_back(part->getId());
		return result;
	}

	void put(CGHeroInstance & hero, ArtifactID id, ArtifactPosition slot)
	{
		// Through the map, which tells a combination where its parts are.
		gameState()->getMap().putArtifactInstance(hero, gameState()->createArtifact(id)->getId(), slot);
	}

	void wear(CGHeroInstance & hero, ArtifactID id)
	{
		const auto slot = ArtifactUtils::getArtEquippedPosition(&hero, id);
		ASSERT_NE(slot, ArtifactPosition(ArtifactPosition::PRE_FIRST)) << id.toArtifact()->getJsonKey();
		put(hero, id, slot);
	}

	void pack(CGHeroInstance & hero, ArtifactID id)
	{
		put(hero, id, ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(hero.artifactsInBackpack.size())));
	}

	/// Carries out the plan and expects that there is nothing left to do.
	void dress(const CGHeroInstance * from = nullptr)
	{
		EXPECT_TRUE(horizons::equip(*cb, *wearer, from));
		EXPECT_TRUE(horizons::planArtifacts(*wearer, from).empty()) << "a second look changes nothing";
	}

	/// Heroes exchange artifacts only where they meet.
	void meet()
	{
		auto * town = expectAt<CGTownInstance>({8, 10, 0});
		enter(*town, *wearer);
		town->setGarrisonedHero(other);
	}

	static bool wears(const CGHeroInstance & hero, ArtifactID id)
	{
		return hero.getArtPos(id, true, false) != ArtifactPosition::PRE_FIRST;
	}
};

TEST_F(HorizonsArtifacts, partsThatAreAllWornAreAssembledWhereTheyAre)
{
	const auto set = named("cloakOfTheUndeadKing");
	for(const auto part : partsOf(set))
		wear(*wearer, part);
	newHorizonsItemDay::beginDay(*wearer);
	const int movement = wearer->movementPointsRemaining();
	ASSERT_TRUE(wearer->artifactsInBackpack.empty());
	dress();
	EXPECT_TRUE(wears(*wearer, set));
	EXPECT_TRUE(wearer->artifactsInBackpack.empty());
	EXPECT_EQ(wearer->movementPointsRemaining(), movement);
	for(const auto part : partsOf(set))
		EXPECT_FALSE(newHorizonsItemDay::beginsTomorrow(*wearer, part)) << "it was worn at dawn and never came off";
}

TEST_F(HorizonsArtifacts, partsInTheBackpackArePutOnFirst)
{
	const auto set = named("armorOfTheDamned");
	const auto parts = partsOf(set);
	for(size_t index = 0; index < parts.size(); ++index)
		index % 2 ? pack(*wearer, parts[index]) : wear(*wearer, parts[index]);
	dress();
	EXPECT_TRUE(wears(*wearer, set));
	EXPECT_TRUE(wearer->artifactsInBackpack.empty());
}

TEST_F(HorizonsArtifacts, aMissingPartLeavesTheOthersAsTheyAre)
{
	const auto parts = partsOf(named("armorOfTheDamned"));
	for(size_t index = 1; index < parts.size(); ++index)
		wear(*wearer, parts[index]);
	EXPECT_TRUE(horizons::planArtifacts(*wearer, nullptr).empty());
}

TEST_F(HorizonsArtifacts, twoHeroesAssembleWhatTheyHoldBetweenThem)
{
	const auto set = named("armorOfTheDamned");
	const auto parts = partsOf(set);
	for(size_t index = 0; index < parts.size(); ++index)
		wear(index % 2 ? *other : *wearer, parts[index]);
	const auto plan = horizons::planArtifacts(*wearer, other);
	ASSERT_EQ(plan.assemblies.size(), 1u);
	EXPECT_EQ(plan.assemblies.front().combination, set);
	EXPECT_EQ(plan.swaps.size(), 2u);
	double worn = 0;
	for(size_t index = 0; index < parts.size(); index += 2)
		worn += parts[index].toArtifact()->getPrice();
	EXPECT_GE(plan.gain, set.toArtifact()->getPrice() - worn);
	meet();
	dress(other);
	EXPECT_TRUE(wears(*wearer, set));
}

TEST_F(HorizonsArtifacts, anAssembledArtifactIsPutOnWhenItIsWorthMoreThanAllItReplaces)
{
	const auto set = named("angelicAlliance");
	const auto sword = named("centaurAxe"), shield = named("shieldOfTheDwarvenLords");
	wear(*wearer, sword);
	wear(*wearer, shield);
	pack(*wearer, set);
	dress();
	EXPECT_TRUE(wears(*wearer, set));
	EXPECT_EQ(wearer->artifactsInBackpack.size(), 2u) << "the sword and the shield";
	EXPECT_FALSE(wears(*wearer, sword));
	EXPECT_FALSE(wears(*wearer, shield));
}

TEST_F(HorizonsArtifacts, anAssembledArtifactStaysPackedWhenItWouldReplaceBetterOnes)
{
	const auto well = named("wizardsWell"), sack = named("endlessSackOfGold");
	ASSERT_GT(3 * sack.toArtifact()->getPrice(), well.toArtifact()->getPrice());
	for(int slot = 0; slot < 5; ++slot)
		wear(*wearer, sack); // The Well takes three of the five places for trinkets.
	pack(*wearer, well);
	EXPECT_TRUE(horizons::planArtifacts(*wearer, nullptr).empty());
}

TEST_F(HorizonsArtifacts, oneSlotServesTheDearerOfTwoCombinations)
{
	const auto greater = named("angelicAlliance"), lesser = named("armorOfTheDamned");
	for(const auto set : {lesser, greater})
		for(const auto part : partsOf(set))
			pack(*wearer, part);
	dress();
	EXPECT_TRUE(wears(*wearer, greater));
	EXPECT_FALSE(wears(*wearer, lesser));
}

TEST_F(HorizonsArtifacts, aWornCombinationMakesRoomForABetterOne)
{
	const auto worn = named("armorOfTheDamned"), better = named("angelicAlliance");
	wear(*wearer, worn);
	pack(*wearer, better);
	dress();
	EXPECT_TRUE(wears(*wearer, better));
	ASSERT_EQ(wearer->artifactsInBackpack.size(), 1u);
	EXPECT_EQ(wearer->artifactsInBackpack.front().getArt()->getTypeId(), worn) << "whole, not in parts";
}

TEST_F(HorizonsArtifacts, aSlotThatAWornCombinationKeepsIsNotOpenToACheaperArtifact)
{
	wear(*wearer, named("armorOfTheDamned"));
	pack(*wearer, named("shieldOfTheDwarvenLords"));
	EXPECT_TRUE(horizons::planArtifacts(*wearer, nullptr).empty());
}

TEST_F(HorizonsArtifacts, anAssembledArtifactIsHandedOver)
{
	const auto set = named("armorOfTheDamned");
	wear(*other, set);
	const auto plan = horizons::planArtifacts(*wearer, other);
	ASSERT_EQ(plan.swaps.size(), 1u);
	EXPECT_TRUE(plan.cleared.empty());
	EXPECT_GE(plan.gain, set.toArtifact()->getPrice());
	meet();
	dress(other);
	EXPECT_TRUE(wears(*wearer, set));
	EXPECT_FALSE(wears(*other, set));
}
