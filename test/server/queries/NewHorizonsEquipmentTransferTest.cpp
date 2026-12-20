/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include <array>
#include "../../mock/TinyMapGameTest.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/ArtifactLocation.h"
#include "../../../server/CGameHandler.h"

namespace
{
class NewHorizonsEquipmentTransfer : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
};
}

TEST_F(NewHorizonsEquipmentTransfer, BothManufacturedItemsKeepIdentityAcrossHeroExchange)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0))
		.hero({6, 5, 0}, HeroTypeID(HeroTypeID::decode("core:ryland")), PlayerColor(0));
	startWithMap(std::move(builder));
	auto * first = findHeroAt({5, 5, 0});
	auto * second = findHeroAt({6, 5, 0});
	ASSERT_NE(first, nullptr);
	ASSERT_NE(second, nullptr);
	GameHandlerTestServer server(gameState(), PlayerColor(0));
	CGameHandler handler(server, gameState());
	handler.heroExchange(first->id, second->id);
	for(const auto & [slot, key] : std::array{
		std::pair{ArtifactPosition::MACH2, "new-horizons:royalSupplyWagon"},
		std::pair{ArtifactPosition::MACH3, "new-horizons:hospitallerPavilion"}})
	{
		for(const auto * hero : {first, second})
			if(hero->getArt(slot)) handler.removeArtifact(ArtifactLocation(hero->id, slot));
		const ArtifactID type(ArtifactID::decode(key));
		ASSERT_TRUE(handler.giveHeroNewArtifact(first, type, slot));
		const auto * original = first->getArt(slot);
		ASSERT_NE(original, nullptr);
		ASSERT_TRUE(handler.moveArtifact(PlayerColor(0), ArtifactLocation(first->id, slot), ArtifactLocation(second->id, slot)));
		EXPECT_EQ(first->getArt(slot), nullptr);
		ASSERT_EQ(second->getArt(slot), original);
		EXPECT_EQ(second->getArt(slot)->getTypeId(), type);
		EXPECT_EQ(newHorizonsEquipment::manufacture(second, slot), FactionID(FactionID::decode("core:castle")));
		EXPECT_EQ(second->getArt(slot)->getType()->manufacturingFaction(), FactionID(FactionID::decode("core:castle")));
	}
}
