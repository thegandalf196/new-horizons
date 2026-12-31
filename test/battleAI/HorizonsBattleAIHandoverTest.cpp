/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../server/battles/MetamagicDoubleCastFixture.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/callback/IClient.h"
#include "../../lib/networkPacks/PacksForServer.h"

namespace
{
/// Captures the requests of a freshly created combat controller.
class HandoverClient final : public IClient
{
public:
	std::vector<MakeAction> requests;

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &, const BattleStateInfoForRetreat &) override
	{
		return std::nullopt;
	}
	int sendRequest(const CPackForServer & request, PlayerColor, bool) override
	{
		const auto * action = dynamic_cast<const MakeAction *>(&request);
		if(!action)
			throw std::logic_error("A battle controller sends battle actions only");
		requests.push_back(*action);
		return static_cast<int>(requests.size());
	}
};

/// The player casts by hand and then lets the computer finish the battle in the same activation.
class HorizonsBattleAIHandover : public metamagicDoubleCastTest::MetamagicDoubleCastTest
{
protected:
	HandoverClient client;
	std::shared_ptr<CBattleCallback> callback;
	std::shared_ptr<CBattleGameInterface> controller;

	void prepareCaster(std::initializer_list<const char *> spells)
	{
		ASSERT_NO_FATAL_FAILURE(prepare(1));
		for(const auto known : {SpellID::BLESS, SpellID::CURSE, SpellID::SLOW})
			attackerSideHero->removeSpellFromSpellbook(known);
		for(const auto * spell : spells)
			attackerSideHero->addSpellToSpellbook(SpellID(SpellID::decode(spell)));
		// A durable target keeps the first cast from ending the battle.
		addStack(BattleSide::DEFENDER, CreatureID(CreatureID::decode("core:pikeman")), BattleHex(rightHex), 100);
	}

	BattleAction atEnemy(const char * spell) const
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = SpellID(SpellID::decode(spell));
		for(const auto * unit : battle()->battleGetAllStacks(false))
			if(unit->unitSide() == BattleSide::DEFENDER && unit->alive() && unit->getCount() > 1)
			{
				action.aimToUnit(unit);
				break;
			}
		return action;
	}

	bool castByHand(const char * spell)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), atEnemy(spell));
	}

	/// The first request of a controller that is created now, as Auto Combat creates it.
	BattleAction handOver()
	{
		callback = std::make_shared<CBattleCallback>(PlayerColor(0), &client);
		callback->onBattleStarted(battle());
		controller = AIFactory::createBattleAI("HorizonsBattleAI");
		controller->initBattleInterface(nullptr, callback);
		const auto * unit = battle()->battleGetStackByID(battle()->getActiveStackID(), false);
		controller->activeStack(BattleID(0), unit);
		EXPECT_EQ(client.requests.size(), 1u);
		return client.requests.empty() ? BattleAction() : client.requests.front().ba;
	}
};

TEST_F(HorizonsBattleAIHandover, TheSpellCastByHandIsNotRepeatedAsTheFollowUp)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster({"core:magicArrow"}));
	// Without a cast before it, this is the spell the computer wants.
	ASSERT_EQ(handOver().spell, SpellID(SpellID::decode("core:magicArrow")));
	client.requests.clear();

	ASSERT_TRUE(castByHand("core:magicArrow"));
	ASSERT_TRUE(offered());
	const auto next = handOver();
	EXPECT_NE(next.actionType, EActionType::HERO_SPELL);
	EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), next));
}

TEST_F(HorizonsBattleAIHandover, AnotherSpellIsStillCastAsTheFollowUp)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster({"core:magicArrow", "core:lightningBolt"}));
	ASSERT_TRUE(castByHand("core:lightningBolt"));
	ASSERT_TRUE(offered());
	const auto next = handOver();
	ASSERT_EQ(next.actionType, EActionType::HERO_SPELL);
	EXPECT_EQ(next.spell, SpellID(SpellID::decode("core:magicArrow")));
	EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), next));
	EXPECT_EQ(state().completedDoubleCasts, 1);
}

TEST_F(HorizonsBattleAIHandover, TheSharedFollowUpRuleStillAdmitsTheMassVariant)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster({"core:slow", "new-horizons:massSlow"}));
	constexpr auto sorcery = "new-horizons:sorceryMagic";
	const SecondarySkill skill(SecondarySkill::decode(sorcery));
	attackerSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({sorcery, "new-horizons:sorceryMagic.temporalist"});
	attackerSideHero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({sorcery, "new-horizons:sorceryMagic.temporalField"});
	ASSERT_TRUE(attackerSideHero->canCastThisSpell(SpellID(SpellID::decode("new-horizons:massSlow")).toSpell()));
	// The mass spell must still benefit a substantial stack after the single-target cast.
	addStack(BattleSide::DEFENDER, CreatureID(CreatureID::decode("core:pikeman")), BattleHex(rightHex + 2), 100);
	ASSERT_TRUE(castByHand("core:slow"));
	ASSERT_TRUE(offered());
	callback = std::make_shared<CBattleCallback>(PlayerColor(0), &client);
	callback->onBattleStarted(battle());
	const auto view = callback->getBattle(BattleID(0));
	const auto repeat = atEnemy("core:slow");
	const auto mass = atEnemy("new-horizons:massSlow");
	EXPECT_TRUE(metamagicDoubleCast::actionRefusal(*view, repeat).has_value());
	EXPECT_FALSE(metamagicDoubleCast::actionRefusal(*view, mass).has_value());
	EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), mass));
	EXPECT_EQ(state().completedDoubleCasts, 1);
}
}
