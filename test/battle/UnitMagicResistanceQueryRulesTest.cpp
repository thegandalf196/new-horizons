/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceTestRules.h"

#include "../mock/BattleFake.h"
#include "../mock/mock_spells_Mechanics.h"
#include "../mock/mock_spells_Spell.h"
#include "../../lib/battle/UnitMagicResistanceQuery.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsMetamagicCore.h"

// The chance to resist a spell under the Resistance rules, on mocks only, so
// that the Windows job (which has no game data) runs it: the shared query and
// the chance the Metamagic core reports answer none once the rules opt in.

namespace
{
class QueryWithRulesFlag final : public battle::UnitMagicResistanceQuery
{
public:
	bool resistanceRules = false;

protected:
	battle::Units adjacentUnits(const battle::Unit &) const override { return {}; }
	bool newHorizonsRulesActive() const override { return true; }
	bool resistanceRulesActive() const override { return resistanceRules; }
};

class BattleWithCapturedRules : public test::battleFakes::BattleFake
{
public:
	JsonNode magicRules;
	const JsonNode & getMagicRules() const override { return magicRules; }
};

std::shared_ptr<Bonus> chanceToResist(int32_t percent)
{
	return std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE, BonusSource::OTHER,
		percent, BonusSourceID());
}

JsonNode currentRulesWithoutTheBlock()
{
	JsonNode rules;
	rules["rulesetVersion"].Integer() = newHorizonsMagic::CURRENT_RULESET_VERSION;
	return rules;
}
}

TEST(UnitMagicResistanceQueryRulesTest, TheQueryAnswersTheChanceWithoutTheRulesAndNoneWithThem)
{
	testing::NiceMock<test::battleFakes::UnitFake> unit;
	unit.redirectBonusesToFake();
	unit.addNewBonus(chanceToResist(40));
	QueryWithRulesFlag query;
	EXPECT_EQ(query.queryBasisPoints(&unit), 4000);
	EXPECT_EQ(query.query(&unit), 40);
	query.resistanceRules = true;
	EXPECT_EQ(query.queryBasisPoints(&unit), 0);
	EXPECT_EQ(query.query(&unit), 0);
	// The flag is the only difference: the source is still there.
	EXPECT_EQ(unit.valOfBonuses(BonusType::MAGIC_RESISTANCE), 40);
}

TEST(UnitMagicResistanceQueryRulesTest, TheMetamagicChanceIsNoneUnderTheRulesBeforeAnythingAddsToIt)
{
	testing::NiceMock<BattleWithCapturedRules> battleState;
	battleState.magicRules = currentRulesWithoutTheBlock();
	testing::NiceMock<test::battleFakes::UnitFake> recipient;
	recipient.redirectBonusesToFake();
	recipient.addNewBonus(chanceToResist(40));
	// The live query asks for the neighbours; there are none.
	ON_CALL(recipient, getPosition()).WillByDefault(testing::Return(BattleHex(5, 5)));
	testing::NiceMock<spells::SpellMock> spell;
	// A spell that is not magical keeps the plain chance: no prayer is asked.
	ON_CALL(spell, isMagical()).WillByDefault(testing::Return(false));
	testing::NiceMock<spells::MechanicsMock> mechanics;
	ON_CALL(mechanics, battle()).WillByDefault(testing::Return(&battleState));
	ON_CALL(mechanics, getSpell()).WillByDefault(testing::Return(&spell));
	ON_CALL(mechanics, getHeroCaster()).WillByDefault(testing::Return(nullptr));

	ASSERT_TRUE(newHorizonsMagic::rulesActive(battleState.magicRules));
	EXPECT_EQ(newHorizonsMetamagic::normalResistanceBasisPoints(mechanics, &recipient), 4000);
	EXPECT_EQ(newHorizonsMetamagic::normalResistancePercent(mechanics, &recipient), 40);

	resistanceRulesForTests::optIn(battleState.magicRules);
	ASSERT_TRUE(resistance::rulesActive(battleState.magicRules));
	// Under the rules the answer comes before the spell and the prayers that
	// would add to the chance are read at all.
	EXPECT_CALL(mechanics, getSpell()).Times(0);
	EXPECT_EQ(newHorizonsMetamagic::normalResistanceBasisPoints(mechanics, &recipient), 0);
	EXPECT_EQ(newHorizonsMetamagic::normalResistancePercent(mechanics, &recipient), 0);
	EXPECT_EQ(recipient.valOfBonuses(BonusType::MAGIC_RESISTANCE), 40);
}
