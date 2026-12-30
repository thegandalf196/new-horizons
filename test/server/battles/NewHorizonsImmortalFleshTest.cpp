/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Immortal Flesh, the Expert ability of Handling of Hazardous Beasts: after every instance of
// damage the topmost surviving Hydra heals to full Health, regaining at most what that damage
// took; fallen Hydras stay dead.
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

namespace newHorizonsImmortalFleshTest
{

namespace
{
constexpr auto BEASTS = "new-horizons:bulwarkOfTheMire";
}

class NewHorizonsImmortalFleshTest : public HeroCommandFixture
{
protected:
	CStack * hydra = nullptr;
	CStack * pikemen = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}

	void prepare(int mastery)
	{
		startGame();
		defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), mastery,
			ChangeValueMode::ABSOLUTE);
		startBattle();
		pikemen = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(80), 5);
		hydra = addStack(BattleSide::DEFENDER, creatureByName("core:chaosHydra"), BattleHex(81), 10);
		ASSERT_NE(pikemen, nullptr);
		ASSERT_NE(hydra, nullptr);
		ASSERT_EQ(hydra->getMaxHealth(), 250u);
	}

	void update(CStack * stack, const std::function<void(battle::CUnitState &)> & mutate)
	{
		auto state = stack->acquireState();
		mutate(*state);
		BattleUnitsChanged change;
		change.battleID = BattleID(0);
		change.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::UPDATE);
		change.changedStacks.back().data = state->save();
		gameHandler->sendAndApply(change);
	}
};

TEST_F(NewHorizonsImmortalFleshTest, TheOwnersTableOnTenHydrasOf250Health)
{
	prepare(3);
	ASSERT_TRUE(beastAbility::has(*hydra, beastAbility::Ability::IMMORTAL_FLESH));
	struct Row { int64_t damage; int32_t casualties; int64_t regenerated; };
	for(const auto & row : {Row{200, 0, 200}, Row{250, 1, 0}, Row{480, 1, 230}, Row{600, 2, 100}})
	{
		SCOPED_TRACE(row.damage);
		auto state = hydra->acquireState();
		int64_t amount = row.damage;
		state->damage(amount);
		EXPECT_EQ(amount, row.damage); // the damage is dealt, then regenerated
		EXPECT_EQ(state->getCount(), 10 - row.casualties);
		EXPECT_EQ(state->getFirstHPleft(), 250); // the topmost Hydra is whole again
		EXPECT_EQ(state->getAvailableHealth(), 2500 - row.damage + row.regenerated);
		EXPECT_EQ(state->getHealth().getResurrected(), 0);
	}
}

TEST_F(NewHorizonsImmortalFleshTest, NeedsExpertAndIsNotAHealthCostRefund)
{
	prepare(2);
	EXPECT_FALSE(beastAbility::has(*hydra, beastAbility::Ability::IMMORTAL_FLESH));
	auto advanced = hydra->acquireState();
	int64_t amount = 200;
	advanced->damage(amount);
	EXPECT_EQ(advanced->getAvailableHealth(), 2300);

	defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), 3, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(beastAbility::has(*hydra, beastAbility::Ability::IMMORTAL_FLESH));
	auto sacrifice = hydra->acquireState();
	int64_t cost = 100;
	sacrifice->damageShadowGiftSacrifice(cost);
	EXPECT_EQ(sacrifice->getAvailableHealth(), 2400);
}

TEST_F(NewHorizonsImmortalFleshTest, AWeakAttackLeavesTheHydrasWholeAndTheForecastAgrees)
{
	prepare(3);
	blockRetaliation(hydra);
	beginCombat();
	const auto forecast = battle()->calculateDmgRange(BattleAttackInfo(pikemen, hydra, 0, false));
	ASSERT_GT(forecast.damage.min, 0);
	ASSERT_LT(forecast.damage.max, 250);
	EXPECT_EQ(forecast.kills.max, 0);
	ASSERT_TRUE(attack(pikemen, hydra->getPosition()));
	EXPECT_EQ(hydra->getCount(), 10);
	EXPECT_EQ(hydra->getFirstHPleft(), 250);
	EXPECT_EQ(hydra->getAvailableHealth(), 2500);
}

TEST_F(NewHorizonsImmortalFleshTest, TheServerShowsTheRegenerationOnlyWhenHealthCameBack)
{
	prepare(3);
	blockRetaliation(hydra);
	beginCombat();
	server.battleAnimations.clear();
	ASSERT_TRUE(attack(pikemen, hydra->getPosition()));
	ASSERT_EQ(hydra->getAvailableHealth(), 2500);
	const auto shown = std::count_if(server.battleAnimations.begin(), server.battleAnimations.end(),
		[this](const BattleAnimationPlayed & pack)
		{
			return pack.animation.getName() == AnimationPath::builtin("NH_IMMORTAL_FLESH").getName()
				&& pack.targets.size() == 1 && pack.targets.front().unitID == static_cast<int32_t>(hydra->unitId());
		});
	EXPECT_EQ(shown, 1);
}

TEST_F(NewHorizonsImmortalFleshTest, WithoutTheAbilityTheServerShowsNoRegeneration)
{
	prepare(2);
	blockRetaliation(hydra);
	beginCombat();
	server.battleAnimations.clear();
	ASSERT_TRUE(attack(pikemen, hydra->getPosition()));
	EXPECT_LT(hydra->getAvailableHealth(), 2500);
	EXPECT_TRUE(std::none_of(server.battleAnimations.begin(), server.battleAnimations.end(),
		[](const BattleAnimationPlayed & pack)
		{ return pack.animation.getName() == AnimationPath::builtin("NH_IMMORTAL_FLESH").getName(); }));
}

TEST_F(NewHorizonsImmortalFleshTest, AnAlreadyWoundedTopHydraRegainsOnlyWhatTheHitTook)
{
	prepare(2);
	update(hydra, [](battle::CUnitState & state) { int64_t amount = 100; state.damage(amount); });
	ASSERT_EQ(hydra->getFirstHPleft(), 150);
	defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), 3, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(beastAbility::has(*hydra, beastAbility::Ability::IMMORTAL_FLESH));
	auto state = hydra->acquireState();
	int64_t amount = 20;
	state->damage(amount);
	EXPECT_EQ(state->getCount(), 10);
	EXPECT_EQ(state->getFirstHPleft(), 150); // undone, never above where the hit found it
	EXPECT_EQ(state->getAvailableHealth(), 2400);
}

TEST_F(NewHorizonsImmortalFleshTest, APolymorphedHydraFormWithAWoundedTopTakesASmallHitWithoutThrowing)
{
	prepare(3);
	// Sixty Pikemen of the Hydras' side become Chaos Hydras: their 600 Health makes a wounded top.
	CStack * morphed = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(115), 60);
	ASSERT_NE(morphed, nullptr);
	update(morphed, [this](battle::CUnitState & state) { state.beginBattleForm(creatureByName("core:chaosHydra"), 2); });
	ASSERT_EQ(morphed->getMaxHealth(), 250u);
	ASSERT_LT(morphed->getFirstHPleft(), 250);
	// The form's ability: while a Chaos Hydra, the stack has Immortal Flesh.
	ASSERT_TRUE(beastAbility::has(*morphed, beastAbility::Ability::IMMORTAL_FLESH));
	const int64_t before = morphed->getAvailableHealth();
	const int32_t topBefore = morphed->getFirstHPleft();

	auto state = morphed->acquireState();
	int64_t amount = 20;
	EXPECT_NO_THROW(state->damage(amount));
	EXPECT_EQ(state->getAvailableHealth(), before);
	EXPECT_EQ(state->getFirstHPleft(), topBefore);

	// The forecasts damage a copy of the same state.
	blockRetaliation(morphed);
	beginCombat();
	EXPECT_NO_THROW(battle()->calculateDmgRange(BattleAttackInfo(pikemen, morphed, 0, false)));
	EXPECT_NO_THROW(battle()->battleEstimateDamage(BattleAttackInfo(pikemen, morphed, 0, false)));
}
}
