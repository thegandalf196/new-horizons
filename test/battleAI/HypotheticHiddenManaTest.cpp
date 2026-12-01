/* HypotheticHiddenManaTest.cpp, part of VCMI engine; GPL v2.0 or later. */
#include "StdInc.h"
#include "../server/battles/CastleSpecialtyFixture.h"
#include "../../AI/BattleAI/HypotheticBattle.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"

// When the AI side casts, an enemy Mindtap hero recovers Mana. The AI's player-scoped
// projection cannot see that hero, and used to reject the whole cast ("Projected Mana
// recovery requires a fighting hero"), so BattleAI never cast against such a hero.
namespace
{
class HiddenManaEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit HiddenManaEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class HypotheticHiddenManaTest : public CastleSpecialtyTest
{
};
}

TEST_F(HypotheticHiddenManaTest, HiddenMindtapRecoveryIsIgnoredWhileUnknownHeroesAreRejected)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:geon", 1, false));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * pikemen = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(4, 5), 100, 1000);
	auto * halberdiers = place(BattleSide::DEFENDER, "core:halberdier", BattleHex(9, 5), 1000, 100);
	ASSERT_TRUE(pikemen && halberdiers);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_EQ(newHorizonsHeroes::mindtapManaPermille(attackerSideHero), 250);

	// The defender's view: the attacking Mindtap hero is hidden.
	auto environment = std::make_shared<HiddenManaEnvironment>(gameState());
	auto view = std::make_shared<CPlayerBattleCallback>(battle(), battle()->sideToPlayer(BattleSide::DEFENDER));
	auto model = std::make_shared<HypotheticBattle>(environment.get(), view);
	ASSERT_EQ(model->battleGetFightingHero(BattleSide::ATTACKER), nullptr);
	const auto mana = attackerSideHero->getManaAvailable();

	SetMana mindtap(attackerSideHero->id, SetMana::Operation::RESTORE_NORMAL, 5);
	EXPECT_NO_THROW(model->getServerCallback()->apply(static_cast<CPackForClient &>(mindtap)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);

	SetMana stranger(ObjectInstanceID(attackerSideHero->id.getNum() + 100000), SetMana::Operation::RESTORE_NORMAL, 5);
	EXPECT_ANY_THROW(model->getServerCallback()->apply(static_cast<CPackForClient &>(stranger)));
}
