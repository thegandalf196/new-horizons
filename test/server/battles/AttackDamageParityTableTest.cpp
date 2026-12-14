/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CBattleInfoCallback.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../server/CGameHandler.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

/// Parity tool for behaviour-preserving combat refactors. With
/// NH_DAMAGE_PARITY_TABLE set to a file path it writes the attack and
/// retaliation damage range of every creature against a fixed reference set,
/// in both directions and both attack modes, once with plain units and once
/// with every unit carrying an Attack and a Defense bonus that is not limited
/// to one attack mode. (A hero's own Attack and Defense are deliberately not
/// inherited by its creatures in New Horizons, so heroes are not a dimension.)
/// Run it on the build before and on the build after a change and compare the
/// two files; identical files mean identical damage numbers.
/// Without the variable the test is skipped, so it costs ordinary runs nothing.
class AttackDamageParityTable : public BattleTestFixture
{
protected:
	static constexpr int32_t stackCount = 10;
	static constexpr int referenceAttackerRowHex = 9 * GameConstants::BFIELD_WIDTH + 2;
	static constexpr int referenceDefenderRowHex = 1 * GameConstants::BFIELD_WIDTH + 2;

	void remove(const CStack * stack)
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		pack.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(pack);
	}

	int trainedAttack = 0;
	int trainedDefense = 0;

	/// NH_DAMAGE_PARITY_RESISTANCE writes the same table from battles whose
	/// captured rules opt in to the Resistance rules, to compare numbers and time.
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		if(!std::getenv("NH_DAMAGE_PARITY_RESISTANCE"))
			return;
		JsonNode rules = LIBRARY->engineSettings()->getValue(EGameSettings::MAGIC_NEW_HORIZONS);
		rules["resistance"]["rulesetVersion"].Integer() = 1;
		rules["resistance"]["penetrationCapBasisPoints"].Integer() = 2500;
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	/// Each half of the table is a battle of its own.
	void startBattleOfUnits(int attack, int defense)
	{
		trainedAttack = attack;
		trainedDefense = defense;
		startGame();
		startBattle();
	}

	CStack * place(BattleSide side, const CreatureID & creature, const BattleHex & position)
	{
		auto * stack = addStack(side, creature, position, stackCount);
		if(!stack)
			return nullptr;
		for(const auto & [skill, amount] : {std::pair{PrimarySkill::ATTACK, trainedAttack}, std::pair{PrimarySkill::DEFENSE, trainedDefense}})
			if(amount != 0)
				stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::PRIMARY_SKILL, BonusSource::OTHER,
					amount, BonusSourceID(), BonusSubtypeID(skill)));
		return stack;
	}

	void endBattleOfUnits()
	{
		TearDown();
		BattleTestFixture::SetUp();
	}

	void line(std::ostream & out, const std::string & label, const CStack * from, const CStack * to, bool shooting, bool retaliation) const
	{
		out << label << '\t' << (retaliation ? "retaliation" : "attack") << '\t' << (shooting ? "ranged" : "melee") << '\t';
		try
		{
			BattleAttackInfo info(from, to, 0, shooting);
			info.retaliation = retaliation;
			const auto estimate = battle()->calculateDmgRange(info);
			out << estimate.damage.min << '\t' << estimate.damage.max << '\t' << estimate.kills.min << '\t' << estimate.kills.max;
		}
		catch(const std::exception & problem)
		{
			out << "refused: " << problem.what();
		}
		out << '\n';
	}

	void pair(std::ostream & out, const std::string & label, const CStack * from, const CStack * to) const
	{
		for(const bool shooting : {false, true})
		{
			line(out, label, from, to, shooting, false);
			line(out, label, to, from, shooting, true);
		}
	}
};

TEST_F(AttackDamageParityTable, WritesEveryCreatureAgainstTheReferenceSet)
{
	const char * path = std::getenv("NH_DAMAGE_PARITY_TABLE");
	if(!path)
		GTEST_SKIP() << "set NH_DAMAGE_PARITY_TABLE to a file path to write the table";

	static const std::array<const char *, 12> referenceNames{
		"core:pikeman", "core:monk", "core:crusader", "core:champion", "core:angel", "core:titan",
		"core:sharpshooter", "core:medusa", "core:hornedDemon", "core:behemoth", "core:blackDragon", "core:magicElemental"};

	std::ofstream out(path, std::ios::trunc);
	ASSERT_TRUE(out.good()) << path;
	std::vector<std::string> halves;
	for(const auto & [unitLabel, unitAttack, unitDefense] : std::array<std::tuple<const char *, int, int>, 2>{{{"plainUnits", 0, 0}, {"trainedUnits", 9, 6}}})
	{
		if(!halves.empty())
			endBattleOfUnits();
		startBattleOfUnits(unitAttack, unitDefense);

		std::vector<std::pair<std::string, const CStack *>> attackers;
		std::vector<std::pair<std::string, const CStack *>> defenders;
		for(size_t index = 0; index < referenceNames.size(); ++index)
		{
			const auto creature = creatureByName(referenceNames[index]);
			attackers.emplace_back(referenceNames[index], place(BattleSide::ATTACKER, creature, BattleHex(referenceAttackerRowHex + static_cast<int>(index))));
			defenders.emplace_back(referenceNames[index], place(BattleSide::DEFENDER, creature, BattleHex(referenceDefenderRowHex + static_cast<int>(index))));
			ASSERT_NE(attackers.back().second, nullptr);
			ASSERT_NE(defenders.back().second, nullptr);
		}

		std::ostringstream half;
		size_t creatures = 0;
		for(const auto & entry : LIBRARY->creh->objects)
		{
			if(!entry)
				continue;
			const auto id = entry->getId();
			const std::string name = entry->getJsonKey();
			half << name << "\tcreatureAttack\t" << entry->getAttack(false) << '\t' << entry->getAttack(true) << '\n';

			const auto * own = place(BattleSide::ATTACKER, id, BattleHex(leftHex));
			const auto * enemy = place(BattleSide::DEFENDER, id, BattleHex(rightHex));
			if(!own || !enemy)
			{
				half << name << "\tnot placed\n";
				if(own) remove(own);
				if(enemy) remove(enemy);
				continue;
			}
			++creatures;
			half << name << "\tunitAttack\t" << own->getAttack(false) << '\t' << own->getAttack(true)
				<< '\t' << enemy->getAttack(false) << '\t' << enemy->getAttack(true) << '\n';
			pair(half, name + "\tmirror", own, enemy);
			for(const auto & [referenceName, reference] : defenders)
				pair(half, name + "\tvs " + referenceName, own, reference);
			for(const auto & [referenceName, reference] : attackers)
				pair(half, referenceName + "\tvs " + name, reference, enemy);
			remove(own);
			remove(enemy);
		}
		EXPECT_GT(creatures, 100u);

		halves.push_back(half.str());
		std::istringstream rows(halves.back());
		for(std::string row; std::getline(rows, row);)
			out << unitLabel << '\t' << row << '\n';
	}
	out.flush();
	ASSERT_TRUE(out.good());
	ASSERT_EQ(halves.size(), 2u);
	EXPECT_NE(halves[0], halves[1]) << "the Attack and Defense bonuses did not reach the damage numbers, so the second half proves nothing";
}
