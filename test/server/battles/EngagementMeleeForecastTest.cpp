/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/battle/NewHorizonsParalyzingGaze.h"

class EngagementMeleeForecastTest : public engagementTest::EngagementForecastFixture
{
};

TEST_F(EngagementMeleeForecastTest, ForecastContainsWhatTheServerDealsAcrossTheMatrix)
{
	startGame();
	startBattle();
	beginCombat();
	for(const auto striker : {Striker::SINGLE, Striker::DOUBLE, Striker::NO_RETALIATION, Striker::SHOOTER})
		for(const auto target : {Target::PLAIN, Target::FIRST_STRIKE, Target::UNLIMITED, Target::RETALIATED, Target::DOOMED})
			for(const auto [attackers, defenders] : {std::pair{10, 30}, std::pair{20, 20}, std::pair{30, 10}})
				for(int seedValue = 1; seedValue <= 20; ++seedValue)
				{
					SCOPED_TRACE(testing::Message() << "striker " << static_cast<int>(striker) << " target "
						<< static_cast<int>(target) << " " << attackers << " vs " << defenders << " seed " << seedValue);
					ASSERT_NO_FATAL_FAILURE(check(striker, target, attackers, defenders, seedValue));
				}
}

TEST_F(EngagementMeleeForecastTest, DescriptionListsTheBlowsInTheServersOrder)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	const auto roles = [&](Striker striker, Target target)
	{
		auto [attacker, defender] = deploy(striker, target, 20, 20);
		std::vector<engagement::BlowRole> result;
		for(const auto & blow : engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}).blows)
			result.push_back(blow.role);
		remove(attacker, defender);
		return result;
	};
	using enum engagement::BlowRole;
	EXPECT_EQ(roles(Striker::SINGLE, Target::PLAIN), (std::vector{PRIMARY, RETALIATION}));
	EXPECT_EQ(roles(Striker::DOUBLE, Target::PLAIN), (std::vector{PRIMARY, RETALIATION, PRIMARY}));
	EXPECT_EQ(roles(Striker::DOUBLE, Target::FIRST_STRIKE), (std::vector{FIRST_STRIKE, PRIMARY, PRIMARY}));
	EXPECT_EQ(roles(Striker::NO_RETALIATION, Target::FIRST_STRIKE), (std::vector{PRIMARY}));
}

TEST_F(EngagementMeleeForecastTest, EachSidesViewDescribesAndForecastsTheSameAttack)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	// The last case: the defender's answer always blinds, a creature ability each side can see,
	// and the blinded Crusaders make no second blow.
	for(const auto & [target, blinds] : {std::pair{Target::PLAIN, false}, std::pair{Target::FIRST_STRIKE, false},
		std::pair{Target::PLAIN, true}})
	{
		auto [attacker, defender] = deploy(Striker::DOUBLE, target, 20, 20);
		if(blinds)
			grant(defender, BonusType::SPELL_AFTER_ATTACK, 100, BonusSubtypeID(SpellID(SpellID::BLIND)));
		const auto full = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		if(blinds)
		{
			EXPECT_EQ(full.afterHit[1].size(), 1u);
			EXPECT_EQ(engagement::walk(*battle(), full, *attacker, *defender, engagement::Roll::MID).blows.size(), 2u);
		}
		const auto fullForecast = engagement::forecast(*battle(), full, *attacker, *defender);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			const CPlayerBattleCallback view(battle(), player);
			const auto seen = engagement::meleeEngagement(view, *attacker, *defender, {attacker->getPosition()});
			EXPECT_EQ(seen.blows, full.blows);
			EXPECT_EQ(seen.unsupported, full.unsupported);
			EXPECT_EQ(seen.afterHit, full.afterHit);
			EXPECT_EQ(seen.shares, full.shares);
			EXPECT_EQ(engagement::walk(view, seen, *attacker, *defender, engagement::Roll::MID).dealt,
				engagement::walk(*battle(), full, *attacker, *defender, engagement::Roll::MID).dealt);
			const auto seenForecast = engagement::forecast(view, seen, *attacker, *defender);
			for(const auto & [a, b] : {std::pair{seenForecast.dealt.damage, fullForecast.dealt.damage},
				std::pair{seenForecast.taken.damage, fullForecast.taken.damage}})
			{
				EXPECT_EQ(a.min, b.min);
				EXPECT_EQ(a.max, b.max);
			}
		}
		remove(attacker, defender);
	}
}

TEST_F(EngagementMeleeForecastTest, EachSidesViewReadsBothHerosPerksAlike)
{
	namespace engagement = battle::engagement;
	startGame();
	// Perks of either hero that change what an attack deals or which blows it makes.
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsCombatSkills::BASTION_PERK_ID}));
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"entrench", "preEmptiveStrike"}));
	const int bulwark = SecondarySkill::decode("new-horizons:bulwarkOfTheMire");
	ASSERT_GE(bulwark, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(bulwark), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();
	const auto compare = [this](const CStack * attacker, const CStack * defender, auto && describe)
	{
		const auto full = describe(static_cast<const CBattleInfoCallback &>(*battle()));
		ASSERT_TRUE(full.supported()) << full.unsupported;
		const auto fullForecast = engagement::forecast(*battle(), full, *attacker, *defender);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			SCOPED_TRACE(testing::Message() << "player " << player.getNum());
			const CPlayerBattleCallback view(battle(), player);
			const auto seen = describe(view);
			EXPECT_EQ(seen.blows, full.blows);
			EXPECT_EQ(seen.unsupported, full.unsupported);
			EXPECT_EQ(seen.shares, full.shares);
			EXPECT_EQ(seen.coupled, full.coupled);
			const auto seenForecast = engagement::forecast(view, seen, *attacker, *defender);
			for(const auto & [a, b] : {std::pair{seenForecast.dealt.damage, fullForecast.dealt.damage},
				std::pair{seenForecast.taken.damage, fullForecast.taken.damage},
				std::pair{seenForecast.dealt.kills, fullForecast.dealt.kills}})
			{
				EXPECT_EQ(a.min, b.min);
				EXPECT_EQ(a.max, b.max);
			}
		}
	};
	// Melee into a defending stack: Battlecraft and Bulwark strike first, Bulwark reflects,
	// No Quarter and Defiant decide the answer, and a gaze token waits on the target.
	for(const bool gazed : {false, true})
	{
		SCOPED_TRACE(gazed ? "gaze token" : "no token");
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			battle()->getSide(side).armorerDefiant = {};
		auto [attacker, defender] = deploy(Striker::DOUBLE, Target::PLAIN, 40, 10);
		spend(defender, [](battle::CUnitState & state) { state.defending = true; });
		if(gazed)
			defender->addNewBonus(std::make_shared<Bonus>(newHorizonsParalyzingGaze::marker()));
		compare(attacker, defender, [&](const CBattleInfoCallback & view)
		{
			return engagement::meleeEngagement(view, *attacker, *defender, {attacker->getPosition()});
		});
		remove(attacker, defender);
	}
	// A volley the target's Counterfire answers.
	auto [shooter, target] = deployVolley(Shooter::DOUBLE, Mark::SHOOTS_BACK, 20, 20);
	compare(shooter, target, [&](const CBattleInfoCallback & view) { return engagement::rangedEngagement(view, *shooter, *target); });
	remove(shooter, target);
}

TEST_F(EngagementMeleeForecastTest, EveryShippedCreatureAttackIsDescribed)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	std::map<std::string, int> causes;
	int melee = 0;
	int shots = 0;
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special)
			continue;
		auto * attacker = addStack(BattleSide::ATTACKER, creature->getId(), BattleHex(5, 5), 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(7, 5), 10);
		ASSERT_TRUE(attacker && defender);
		const auto described = [&](const engagement::Engagement & description, int & count)
		{
			++count;
			if(!description.supported())
				++causes[creature->getJsonKey() + ": " + description.unsupported];
		};
		described(engagement::meleeEngagement(*battle(), *attacker, *defender, {BattleHex(6, 5)}), melee);
		remove(attacker, defender);
		if(!creature->hasBonusOfType(BonusType::SHOOTER))
			continue;
		attacker = addStack(BattleSide::ATTACKER, creature->getId(), BattleHex(2, 5), 10);
		defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(12, 5), 10);
		ASSERT_TRUE(attacker && defender);
		described(engagement::rangedEngagement(*battle(), *attacker, *defender), shots);
		remove(attacker, defender);
	}
	EXPECT_GT(melee, 140);
	EXPECT_GE(shots, 30);
	EXPECT_EQ(causes, (std::map<std::string, int>{}));
}

TEST_F(EngagementMeleeForecastTest, EveryShippedCreatureFightsAsTheServerResolves)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	// The armies the battle started with stay, so that a destroyed stack does not end it.
	std::set<uint32_t> armies;
	for(const auto * unit : battle()->battleGetAllUnits(true))
		armies.insert(unit->unitId());
	const auto clear = [this, &armies]
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(true))
			if(!armies.contains(unit->unitId()))
				pack.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!pack.changedStacks.empty())
			gameHandler->sendAndApply(pack);
	};
	int compared = 0;
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special)
			continue;
		for(const auto * partner : {"core:swordsman", "core:marksman", "core:efreetSultan"})
			for(const bool attacking : {true, false})
				for(int seedValue = 1; seedValue <= 2; ++seedValue)
				{
					// A struck stack that regenerates may act next and heal before the result is read.
					if(!attacking && creature->hasBonusOfType(BonusType::HP_REGENERATION))
						continue;
					SCOPED_TRACE(testing::Message() << creature->getJsonKey() << (attacking ? " strikes " : " struck by ") << partner
						<< " seed " << seedValue);
					const auto own = creature->getId();
					const auto other = creatureByName(partner);
					auto * attacker = addStack(BattleSide::ATTACKER, attacking ? own : other, BattleHex(5, 5), 10);
					auto * defender = addStack(BattleSide::DEFENDER, attacking ? other : own, BattleHex(6, 5), 10);
					ASSERT_TRUE(attacker && defender);
					calm(attacker, defender);
					const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
					if(description.supported())
					{
						++compared;
						verify(description, attacker, defender, seedValue, [&] { return attack(attacker, defender->getPosition()); });
					}
					clear();
					if(HasFatalFailure())
						return;
				}
		if(!creature->hasBonusOfType(BonusType::SHOOTER))
			continue;
		for(int seedValue = 1; seedValue <= 2; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << creature->getJsonKey() << " shoots, seed " << seedValue);
			int dist = 10;
			if(const auto lim = creature->getBonus(Selector::type()(BonusType::LIMITED_SHOOTING_RANGE)); lim && lim->val > 0)
				dist = std::clamp<int>(lim->val, 2, 10);
			auto * shooter = addStack(BattleSide::ATTACKER, creature->getId(), BattleHex(12 - dist, 5), 10);
			auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:marksman"), BattleHex(12, 5), 10);
			ASSERT_TRUE(shooter && target);
			calm(shooter, target);
			const auto description = engagement::rangedEngagement(*battle(), *shooter, *target);
			if(description.supported())
			{
				++compared;
				verify(description, shooter, target, seedValue, [&] { return shoot(shooter, target); });
			}
			clear();
			if(HasFatalFailure())
				return;
		}
	}
	EXPECT_GT(compared, 800);
}

TEST_F(EngagementMeleeForecastTest, ARegeneratingDefenderIsReadFromTheBlowsTheServerStruck)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	// The struck stack may act next and heal before its health can be read: read what the
	// server's blows took from it instead.
	int compared = 0;
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special || !creature->hasBonusOfType(BonusType::HP_REGENERATION))
			continue;
		for(const auto * name : {"core:swordsman", "core:crusader"})
			for(int seedValue = 1; seedValue <= 4; ++seedValue)
			{
				SCOPED_TRACE(testing::Message() << creature->getJsonKey() << " struck by " << name << " seed " << seedValue);
				auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(name), BattleHex(5, 5), 10);
				auto * defender = addStack(BattleSide::DEFENDER, creature->getId(), BattleHex(6, 5), 10);
				ASSERT_TRUE(attacker && defender);
				calm(attacker, defender);
				const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
				ASSERT_TRUE(description.supported()) << description.unsupported;
				const CPlayerBattleCallback view(battle(), battle()->sideToPlayer(attacker->unitSide()));
				const auto shown = engagement::forecast(view, description, *attacker, *defender);
				const auto attackerHealth = attacker->getAvailableHealth();
				gameHandler->randomizer->setSeed(seedValue);
				server.attacks.clear();
				ASSERT_TRUE(attack(attacker, defender->getPosition()));
				int64_t dealt = 0;
				int64_t killed = 0;
				for(const auto & made : server.attacks)
					for(const auto & hit : made.bsa)
						if(made.stackAttacking == attacker->unitId() && hit.stackAttacked == defender->unitId())
						{
							dealt += hit.damageAmount;
							killed += hit.killedAmount;
						}
				expectWithin(dealt, shown.dealt.damage, "damage dealt");
				expectWithin(killed, shown.dealt.kills, "kills");
				expectWithin(attackerHealth - attacker->getAvailableHealth(), shown.taken.damage, "damage taken");
				++compared;
				remove(attacker, defender);
			}
	}
	EXPECT_GE(compared, 24) << "trolls, wights and wraiths";
}

TEST_F(EngagementMeleeForecastTest, VolleyForecastContainsWhatTheServerDealsAcrossTheMatrix)
{
	startGame();
	startBattle();
	beginCombat();
	for(const auto shooter : {Shooter::SINGLE, Shooter::DOUBLE, Shooter::LAST_SHOT})
		for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK, Mark::SHOOTS_FIRST, Mark::DOOMED})
			for(const auto [attackers, defenders] : {std::pair{10, 30}, std::pair{20, 20}, std::pair{30, 10}})
				for(int seedValue = 1; seedValue <= 20; ++seedValue)
				{
					SCOPED_TRACE(testing::Message() << "shooter " << static_cast<int>(shooter) << " mark "
						<< static_cast<int>(mark) << " " << attackers << " vs " << defenders << " seed " << seedValue);
					ASSERT_NO_FATAL_FAILURE(checkVolley(shooter, mark, attackers, defenders, seedValue));
				}
}

TEST_F(EngagementMeleeForecastTest, VolleyDescriptionListsTheShotsInTheServersOrder)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	const auto roles = [&](Shooter shooter, Mark mark)
	{
		auto [attacker, defender] = deployVolley(shooter, mark, 20, 20);
		std::vector<engagement::BlowRole> result;
		for(const auto & blow : engagement::rangedEngagement(*battle(), *attacker, *defender).blows)
			result.push_back(blow.role);
		remove(attacker, defender);
		return result;
	};
	using enum engagement::BlowRole;
	EXPECT_EQ(roles(Shooter::SINGLE, Mark::PLAIN), (std::vector{PRIMARY}));
	EXPECT_EQ(roles(Shooter::DOUBLE, Mark::PLAIN), (std::vector{PRIMARY, PRIMARY}));
	EXPECT_EQ(roles(Shooter::DOUBLE, Mark::SHOOTS_BACK), (std::vector{PRIMARY, RANGED_RETALIATION, PRIMARY}));
	EXPECT_EQ(roles(Shooter::DOUBLE, Mark::SHOOTS_FIRST), (std::vector{RANGED_RETALIATION, PRIMARY, PRIMARY}));
}

TEST_F(EngagementMeleeForecastTest, CounterfireAnswersTheFirstShotThatHurtsOnceARound)
{
	namespace engagement = battle::engagement;
	startGame();
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	ASSERT_TRUE(defenderSideHero->hasActivePerk(std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)));
	startBattle();
	beginCombat();
	for(const auto [attackers, defenders] : {std::pair{10, 30}, std::pair{20, 20}, std::pair{30, 10}})
		for(int seedValue = 1; seedValue <= 20; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << attackers << " vs " << defenders << " seed " << seedValue);
			auto [attacker, defender] = deployVolley(Shooter::DOUBLE, Mark::PLAIN, attackers, defenders);
			std::vector<engagement::BlowRole> roles;
			const auto description = engagement::rangedEngagement(*battle(), *attacker, *defender);
			for(const auto & blow : engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID).blows)
				roles.push_back(blow.blow.role);
			using enum engagement::BlowRole;
			EXPECT_EQ(roles, (std::vector{PRIMARY, COUNTERFIRE, PRIMARY}));
			ASSERT_NO_FATAL_FAILURE(verify(description, attacker, defender, seedValue, [&] { return shoot(attacker, defender); }));
		}
}

TEST_F(EngagementMeleeForecastTest, EachSidesViewDescribesAndForecastsTheSameVolley)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK, Mark::SHOOTS_FIRST})
	{
		auto [attacker, defender] = deployVolley(Shooter::DOUBLE, mark, 20, 20);
		const auto full = engagement::rangedEngagement(*battle(), *attacker, *defender);
		const auto fullForecast = engagement::forecast(*battle(), full, *attacker, *defender);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			const CPlayerBattleCallback view(battle(), player);
			const auto seen = engagement::rangedEngagement(view, *attacker, *defender);
			EXPECT_EQ(seen.blows, full.blows);
			EXPECT_EQ(seen.unsupported, full.unsupported);
			const auto seenForecast = engagement::forecast(view, seen, *attacker, *defender);
			EXPECT_EQ(seenForecast.dealt.damage.max, fullForecast.dealt.damage.max);
			EXPECT_EQ(seenForecast.taken.damage.max, fullForecast.taken.damage.max);
		}
		remove(attacker, defender);
	}
}

TEST_F(EngagementMeleeForecastTest, LuckWidensTheForecastToWhatTheServerMayDeal)
{
	startGame();
	startBattle();
	beginCombat();
	// A rolled Luck needs many seeds to be struck both ways; Perfect Fortune is certain.
	for(const auto [luck, seeds] : {std::pair{Fortune::UNLUCKY, 200}, std::pair{Fortune::LUCKY, 200}, std::pair{Fortune::CERTAIN, 20}})
	{
		fortune = luck;
		luckyBlows = 0;
		for(const auto striker : {Striker::SINGLE, Striker::DOUBLE})
			for(const auto target : {Target::PLAIN, Target::FIRST_STRIKE})
				for(int seedValue = 1; seedValue <= seeds; ++seedValue)
				{
					SCOPED_TRACE(testing::Message() << "luck " << static_cast<int>(luck) << " striker "
						<< static_cast<int>(striker) << " target " << static_cast<int>(target) << " seed " << seedValue);
					ASSERT_NO_FATAL_FAILURE(check(striker, target, 20, 20, seedValue));
				}
		for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK})
			for(int seedValue = 1; seedValue <= seeds; ++seedValue)
			{
				SCOPED_TRACE(testing::Message() << "luck " << static_cast<int>(luck) << " mark "
					<< static_cast<int>(mark) << " seed " << seedValue);
				ASSERT_NO_FATAL_FAILURE(checkVolley(Shooter::DOUBLE, mark, 20, 20, seedValue));
			}
		if(luck == Fortune::UNLUCKY)
			EXPECT_EQ(luckyBlows, 0);
		else
			EXPECT_GT(luckyBlows, 0) << "the cells must include lucky strikes";
	}
}

TEST_F(EngagementMeleeForecastTest, TheTopOfARangeNamesTheLuckItNeeds)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	const auto shown = [&](Fortune luck)
	{
		fortune = luck;
		auto [attacker, defender] = deploy(Striker::SINGLE, Target::PLAIN, 20, 40);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		const auto result = engagement::forecast(*battle(), description, *attacker, *defender);
		const auto middle = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID);
		remove(attacker, defender);
		return std::pair{result, middle};
	};
	const auto [plain, plainMiddle] = shown(Fortune::NONE);
	const auto [lucky, luckyMiddle] = shown(Fortune::LUCKY);
	const auto [unlucky, unluckyMiddle] = shown(Fortune::UNLUCKY);
	const auto [certain, certainMiddle] = shown(Fortune::CERTAIN);
	EXPECT_EQ(plain.dealtTop, engagement::Chance::NONE);
	EXPECT_EQ(lucky.dealtTop, engagement::Chance::LUCK);
	EXPECT_EQ(lucky.takenTop, engagement::Chance::LUCK) << "the answer's top needs the defender's lucky strike";
	EXPECT_GT(lucky.dealt.damage.max, plain.dealt.damage.max);
	EXPECT_EQ(lucky.dealt.damage.min, plain.dealt.damage.min);
	EXPECT_LT(unlucky.dealt.damage.min, plain.dealt.damage.min);
	EXPECT_EQ(unlucky.dealtTop, engagement::Chance::NONE);
	EXPECT_EQ(luckyMiddle.dealt, plainMiddle.dealt) << "the AI's middle walk counts no chance";
	EXPECT_EQ(certain.dealtTop, engagement::Chance::NONE) << "Perfect Fortune is certain, not a chance";
	EXPECT_GT(certain.dealt.damage.min, plain.dealt.damage.min);
	EXPECT_GT(certainMiddle.dealt, plainMiddle.dealt);
}
