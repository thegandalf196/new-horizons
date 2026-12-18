/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "HistoricalOrderFixture.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/ArcaneInspiration.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/NewHorizonsBloodrage.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/NewHorizonsConfluxCombatSpecialties.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/battle/PassiveDivineMandate.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/IdentifierStorage.h"
#include "../../../lib/modding/ModScope.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/networkPacks/SetStackEffect.h"

#include <chrono>
#include <map>
#include <sstream>

namespace
{
struct ContainmentBystander
{
	BattleSide side = BattleSide::DEFENDER;
	const char * creature = "core:swordsman";
	BattleHex hex = BattleHex::INVALID;
	int count = 50;
	std::function<void(CStack *)> prepare;
};

struct ContainmentCase
{
	std::string label;
	const char * attacker = "core:swordsman";
	const char * defender = "core:swordsman";
	int attackers = 10;
	int defenders = 300;
	bool ranged = false;
	BattleHex attackerHex = BattleHex::INVALID;
	BattleHex defenderHex = BattleHex::INVALID;
	BattleHex moveFrom = BattleHex::INVALID;
	std::vector<ContainmentBystander> bystanders;
	std::function<void(CStack *, CStack *, const std::vector<CStack *> &)> prepare;
	int seeds = 20;
};

struct ContainmentTally
{
	int described = 0;
	int seedRuns = 0;
	int failedCases = 0;
	std::map<std::string, int> refused;
	std::map<std::string, int> notShown;
	std::vector<std::string> failures;

	std::string summary(double seconds) const
	{
		std::ostringstream out;
		out << "Containment sweep: described=" << described << " seedRuns=" << seedRuns
			<< " failedCases=" << failedCases << " time=" << seconds << "s\n";
		if(!refused.empty())
		{
			out << "  Refused:\n";
			for(const auto & [cause, n] : refused)
				out << "    [" << n << "] " << cause << "\n";
		}
		if(!notShown.empty())
		{
			out << "  Not shown:\n";
			for(const auto & [cause, n] : notShown)
				out << "    [" << n << "] " << cause << "\n";
		}
		if(!failures.empty())
		{
			out << "  Failures:\n";
			for(const auto & f : failures)
				out << "    " << f << "\n";
		}
		return out.str();
	}
};

std::shared_ptr<Bonus> containmentFireShieldSpell(int value)
{
	const auto script = ScriptID(*LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", "fireShield", false));
	auto bonus = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::COMBAT_EVENT_TRIGGER, BonusSource::SPELL_EFFECT,
		value, BonusSourceID(SpellID(SpellID::FIRE_SHIELD)), BonusSubtypeID(script));
	bonus->turnsRemain = 3;
	bonus->stacking = "fireShield";
	return bonus;
}

std::shared_ptr<Bonus> containmentVampirismSpell(int value)
{
	const auto script = ScriptID(*LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", "vampirism", false));
	return std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::COMBAT_EVENT_TRIGGER,
		BonusSource::SPELL_EFFECT, value, BonusSourceID(), BonusSubtypeID(script));
}

bool containmentInRange(int64_t value, const DamageRange & range)
{
	return value >= range.min && value <= range.max;
}
}

class EngagementContainmentSweepTest : public engagementTest::EngagementForecastFixture
{
protected:
	ContainmentTally tally;
	bool enableCleave = false;
	bool useHistoricalOrders = false;
	std::string attackerHeroId;
	int attackerHeroLevel = 1;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		if(useHistoricalOrders)
		{
			const JsonNode file(JsonPath::builtin("config/newHorizonsCombatV3"));
			historicalOrderTest::install(*loaded, file["combat"]["heroCommands"]);
		}
		if(enableCleave)
		{
			auto perkRules = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
			for(auto & perk : perkRules["skills"][newHorizonsOffense::SKILL]["perks"].Vector())
				if(perk["id"].String() == newHorizonsOffense::CLEAVE)
					perk["effect"]["status"].String() = "active";
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perkRules);
		}
	}

	void startWithCustomHero(const char * heroKey, int level)
	{
		const auto id = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "hero", heroKey, false);
		ASSERT_TRUE(id.has_value()) << heroKey;
		const CreatureID token(0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false)
			.playerActive(PlayerColor(0))
			.playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(*id), PlayerColor(0)).heroGarrison({{token, 1}})
			.hero({7, 7, 0}, HeroTypeID(0), PlayerColor(1)).heroGarrison({{token, 1}});
		startWithMap(std::move(builder));
		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		gameHandler->randomizer->setSeed(seed);
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		defenderSideHero = findHeroByOwner(PlayerColor(1));
		ASSERT_TRUE(attackerSideHero && defenderSideHero);
		attackerSideHero->level = level;
		attackerSideHero->initHero(*gameHandler->randomizer);
		attackerSideHero->level = level;
		for(auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE, PrimarySkill::SPELL_POWER, PrimarySkill::KNOWLEDGE})
		{
			attackerSideHero->setPrimarySkill(skill, 0, ChangeValueMode::ABSOLUTE);
			defenderSideHero->setPrimarySkill(skill, 0, ChangeValueMode::ABSOLUTE);
		}
		for(int i = 0; i < LIBRARY->skillh->size(); ++i)
			defenderSideHero->setSecSkillLevel(SecondarySkill(i), 0, ChangeValueMode::ABSOLUTE);
		for(const auto & bonus : defenderSideHero->getHeroType()->specialty)
			defenderSideHero->removeBonus(bonus);
		const_cast<newHorizonsHeroes::PerkState &>(defenderSideHero->getPerkState()).replaceSelected({});
	}

	struct PlacedStacks
	{
		CStack * attacker = nullptr;
		CStack * defender = nullptr;
		std::vector<CStack *> bystanders;
	};

	PlacedStacks placeCase(const ContainmentCase & spec)
	{
		PlacedStacks placed;
		const BattleHex aHex = spec.attackerHex.isValid() ? spec.attackerHex : BattleHex(spec.ranged ? 2 : 5, 5);
		const BattleHex dHex = spec.defenderHex.isValid() ? spec.defenderHex : BattleHex(spec.ranged ? 12 : 6, 5);
		placed.attacker = addStack(BattleSide::ATTACKER, creatureByName(spec.attacker), aHex, spec.attackers);
		placed.defender = addStack(BattleSide::DEFENDER, creatureByName(spec.defender), dHex, spec.defenders);
		if(!placed.attacker || !placed.defender)
			return placed;
		calm(placed.attacker, placed.defender);
		for(const auto & b : spec.bystanders)
		{
			auto * stack = addStack(b.side, creatureByName(b.creature), b.hex, b.count);
			if(stack)
			{
				calm(stack, placed.defender);
				if(b.prepare)
					b.prepare(stack);
				placed.bystanders.push_back(stack);
			}
		}
		if(spec.prepare)
			spec.prepare(placed.attacker, placed.defender, placed.bystanders);
		return placed;
	}

	void clearCase(const PlacedStacks & placed)
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * s : placed.bystanders)
			if(s && battle()->battleGetUnitByID(s->unitId()))
				pack.changedStacks.emplace_back(s->unitId(), UnitChanges::EOperation::REMOVE);
		if(placed.attacker && battle()->battleGetUnitByID(placed.attacker->unitId()))
			pack.changedStacks.emplace_back(placed.attacker->unitId(), UnitChanges::EOperation::REMOVE);
		if(placed.defender && battle()->battleGetUnitByID(placed.defender->unitId()))
			pack.changedStacks.emplace_back(placed.defender->unitId(), UnitChanges::EOperation::REMOVE);
		if(!pack.changedStacks.empty())
			gameHandler->sendAndApply(pack);
		std::erase_if(battle()->stacks, [](const auto & s) { return s && s->isGhost(); });
		server.attacks.clear();
		server.injuries.clear();
		server.casts.clear();
	}

	battle::engagement::Engagement describeCase(const ContainmentCase & spec, const CStack * attacker, const CStack * defender,
		bool & reachable)
	{
		reachable = true;
		if(spec.ranged)
			return battle::engagement::rangedEngagement(*battle(), *attacker, *defender);
		if(spec.moveFrom.isValid())
		{
			const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[spec.moveFrom.toInt()]);
			if(distance <= 0 || distance > static_cast<int>(attacker->getMovementRange()))
			{
				reachable = false;
				return {};
			}
			battle::engagement::Leg leg;
			leg.from = spec.moveFrom;
			leg.distance = distance;
			leg.voluntaryFlight = attacker->hasBonusOfType(BonusType::FLYING) ? distance : 0;
			return battle::engagement::meleeEngagement(*battle(), *attacker, *defender, leg);
		}
		battle::engagement::Leg standLeg;
		standLeg.from = attacker->getPosition();
		return battle::engagement::meleeEngagement(*battle(), *attacker, *defender, standLeg);
	}

	void checkCase(const ContainmentCase & spec)
	{
		const auto side0Init = battle()->getSide(BattleSide::ATTACKER);
		const auto side1Init = battle()->getSide(BattleSide::DEFENDER);
		auto restoreSides = [&]()
		{
			battle()->getSide(BattleSide::ATTACKER) = side0Init;
			battle()->getSide(BattleSide::DEFENDER) = side1Init;
		};

		const auto probe = placeCase(spec);
		if(!probe.attacker || !probe.defender)
		{
			clearCase(probe);
			restoreSides();
			ADD_FAILURE() << "failed to place " << spec.label;
			return;
		}
		bool reachable = true;
		const auto description = describeCase(spec, probe.attacker, probe.defender, reachable);
		if(!reachable)
		{
			clearCase(probe);
			restoreSides();
			return;
		}
		if(!description.supported())
		{
			++tally.refused[description.unsupported];
			clearCase(probe);
			restoreSides();
			return;
		}
		const CPlayerBattleCallback view(battle(), battle()->sideToPlayer(probe.attacker->unitSide()));
		const auto shown = battle::engagement::forecast(view, description, *probe.attacker, *probe.defender);
		if(!shown.spanned)
		{
			++tally.notShown[shown.unspanned];
			clearCase(probe);
			restoreSides();
			return;
		}
		// Map bystander index -> expected shared range from this forecast (by index, since unitIds match placement order).
		std::vector<DamageEstimation> bystanderExpected(probe.bystanders.size());
		for(size_t i = 0; i < probe.bystanders.size(); ++i)
			bystanderExpected[i] = sharedOn(shown, *probe.bystanders[i]);
		clearCase(probe);
		restoreSides();

		++tally.described;
		int failedSeeds = 0;
		std::string firstMismatch;
		for(int s = 1; s <= spec.seeds; ++s)
		{
			++tally.seedRuns;
			const auto placed = placeCase(spec);
			ASSERT_TRUE(placed.attacker && placed.defender) << spec.label << " seed " << s;
			const int64_t dHp0 = placed.defender->getAvailableHealth();
			const int64_t dCnt0 = placed.defender->getCount();
			const int64_t aHp0 = placed.attacker->getAvailableHealth();
			const int64_t aCnt0 = placed.attacker->getCount();
			std::vector<std::pair<int64_t, int64_t>> bBefore;
			bBefore.reserve(placed.bystanders.size());
			for(const auto * b : placed.bystanders)
				bBefore.emplace_back(b->getAvailableHealth(), b->getCount());

			gameHandler->randomizer->setSeed(s);
			server.attacks.clear();
			server.injuries.clear();
			bool captured = false;
			int64_t dHp1 = 0, dCnt1 = 0, aHp1 = 0, aCnt1 = 0;
			std::vector<std::pair<int64_t, int64_t>> bAfter(placed.bystanders.size());
			auto snapshotNow = [&]()
			{
				dHp1 = placed.defender->getAvailableHealth();
				dCnt1 = placed.defender->getCount();
				aHp1 = placed.attacker->getAvailableHealth();
				aCnt1 = placed.attacker->getCount();
				for(size_t i = 0; i < placed.bystanders.size(); ++i)
					bAfter[i] = {placed.bystanders[i]->getAvailableHealth(), placed.bystanders[i]->getCount()};
				captured = true;
			};
			server.beforeApply = [&](const CPackForClient & pack)
			{
				// Capture at EndAction so the next unit's activation (e.g. Regeneration) is excluded.
				if(!captured && dynamic_cast<const EndAction *>(&pack))
					snapshotNow();
			};
			bool ok = false;
			if(spec.ranged)
				ok = shoot(placed.attacker, placed.defender);
			else if(spec.moveFrom.isValid())
			{
				battle()->activeStack = placed.attacker->unitId();
				ok = gameHandler->battles->makePlayerBattleAction(BattleID(0),
					battle()->sideToPlayer(placed.attacker->unitSide()),
					BattleAction::makeMeleeAttack(placed.attacker, placed.defender->getPosition(), spec.moveFrom));
			}
			else
				ok = attack(placed.attacker, placed.defender->getPosition());
			server.beforeApply = {};
			if(!captured)
				snapshotNow();

			const int64_t dealt = dHp0 - dHp1;
			const int64_t killed = dCnt0 - dCnt1;
			const int64_t taken = aHp0 - aHp1;
			const int64_t lost = aCnt0 - aCnt1;

			std::ostringstream err;
			if(!ok)
				err << "server rejected action; ";
			auto checkMetric = [&](const char * who, const char * metric, int64_t actual, const DamageRange & rng)
			{
				if(!containmentInRange(actual, rng))
					err << who << "." << metric << "=" << actual << " not in [" << rng.min << "," << rng.max << "]; ";
			};
			checkMetric("defender", "dealt", dealt, shown.dealt.damage);
			checkMetric("defender", "kills", killed, shown.dealt.kills);
			checkMetric("attacker", "taken", taken, shown.taken.damage);
			checkMetric("attacker", "lost", lost, shown.taken.kills);
			for(size_t i = 0; i < placed.bystanders.size(); ++i)
			{
				const int64_t bDmg = bBefore[i].first - bAfter[i].first;
				const int64_t bKills = bBefore[i].second - bAfter[i].second;
				const std::string name = std::string("bystander[") + std::to_string(i) + ":" + spec.bystanders[i].creature + "]";
				checkMetric(name.c_str(), "dealt", bDmg, bystanderExpected[i].damage);
				checkMetric(name.c_str(), "kills", bKills, bystanderExpected[i].kills);
			}
			if(!err.str().empty())
			{
				++failedSeeds;
				if(firstMismatch.empty())
				{
					std::ostringstream msg;
					msg << spec.label << " (seed " << s << "): " << err.str();
					firstMismatch = msg.str();
				}
			}
			clearCase(placed);
			restoreSides();
		}
		if(failedSeeds > 0)
		{
			++tally.failedCases;
			std::ostringstream rec;
			rec << firstMismatch << "[" << failedSeeds << "/" << spec.seeds << " seeds failed]";
			tally.failures.push_back(rec.str());
			ADD_FAILURE() << rec.str();
		}
	}

	void armReprisal(CStack * unit, int spellPower = 10)
	{
		SetStackEffect inspired;
		inspired.battleID = BattleID(0);
		inspired.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{arcaneInspiration::activeMarker(
			{spellPower, arcaneInspiration::REPRISAL, false}, battle()->battleGetOwner(unit), battle()->getRound())});
		gameHandler->sendAndApply(inspired);
	}

	void woundStack(CStack * unit, int64_t amount)
	{
		spend(unit, [amount](battle::CUnitState & state)
		{
			int64_t w = amount;
			state.damage(w);
		});
	}
};

TEST_F(EngagementContainmentSweepTest, TargetedReviewShapes)
{
	const auto t0 = std::chrono::steady_clock::now();
	startGame();
	startBattle();
	beginCombat();

	// 1. Fire Shield (creature and spell), 1-blow and 2-blow, with and without retaliation
	for(const auto * striker : {"core:swordsman", "core:crusader"})
		for(const bool noRetal : {false, true})
		{
			ContainmentCase c;
			c.label = std::string("FireShield creature: ") + striker + (noRetal ? " noRetal" : " retal");
			c.attacker = striker;
			c.defender = "core:efreetSultan";
			c.attackers = 10;
			c.defenders = 10;
			c.seeds = 300;
			c.prepare = [this, noRetal](CStack * a, CStack *, const std::vector<CStack *> &) { if(noRetal) blockRetaliation(a); };
			checkCase(c);

			ContainmentCase sp = c;
			sp.label = std::string("FireShield spell: ") + striker + (noRetal ? " noRetal" : " retal");
			sp.defender = "core:swordsman";
			sp.defenders = 20;
			sp.prepare = [this, noRetal](CStack * a, CStack * d, const std::vector<CStack *> &)
			{
				if(noRetal)
					blockRetaliation(a);
				d->addNewBonus(containmentFireShieldSpell(30));
			};
			checkCase(sp);
		}

	// 2. Arcane Reprisal: 1-blow and 2-blow, with and without retaliation
	for(const auto * striker : {"core:swordsman", "core:crusader"})
		for(const bool noRetal : {false, true})
		{
			ContainmentCase c;
			c.label = std::string("ArcaneReprisal: ") + striker + (noRetal ? " noRetal" : " retal");
			c.attacker = striker;
			c.defender = "core:swordsman";
			c.attackers = 15;
			c.defenders = 20;
			c.seeds = 300;
			c.prepare = [this, noRetal](CStack * a, CStack * d, const std::vector<CStack *> &)
			{
				if(noRetal)
					blockRetaliation(a);
				armReprisal(d, 10);
			};
			checkCase(c);
		}

	// 3. Bulwark reflection (Defending, preemptive spent & unspent), 1-blow and 2-blow, with/without retal
	{
		const int bulwark = SecondarySkill::decode("new-horizons:bulwarkOfTheMire");
		ASSERT_GE(bulwark, 0);
		defenderSideHero->setSecSkillLevel(SecondarySkill(bulwark), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		defenderSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 20, ChangeValueMode::ABSOLUTE);
		for(const auto * striker : {"core:swordsman", "core:crusader"})
			for(const bool noRetal : {false, true})
				for(const bool spentPreempt : {false, true})
				{
					ContainmentCase c;
					c.label = std::string("Bulwark: ") + striker + (noRetal ? " noRetal" : " retal")
						+ (spentPreempt ? " preemptSpent" : " preemptReady");
					c.attacker = striker;
					c.defender = "core:swordsman";
					c.attackers = 15;
					c.defenders = 20;
					c.seeds = 300;
					c.prepare = [this, noRetal, spentPreempt](CStack * a, CStack * d, const std::vector<CStack *> &)
					{
						if(noRetal)
							blockRetaliation(a);
						battle()->activeStack = d->unitId();
						EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
							battle()->sideToPlayer(BattleSide::DEFENDER), BattleAction::makeDefend(d)));
						if(spentPreempt)
							spend(d, [](battle::CUnitState & st) { st.bulwarkPreemptiveUsed = true; });
					};
					checkCase(c);
				}
		defenderSideHero->setSecSkillLevel(SecondarySkill(bulwark), 0, ChangeValueMode::ABSOLUTE);
		defenderSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 0, ChangeValueMode::ABSOLUTE);
	}

	// 4. S1: Charge + Knightly Valor on an area attacker (Chaos Hydras moving 3+ hexes)
	{
		ContainmentCase c;
		c.label = "S1 Charge+KnightlyValor 1 ChaosHydra area";
		c.attacker = "core:chaosHydra";
		c.defender = "core:swordsman";
		c.attackers = 1;
		c.defenders = 40;
		c.attackerHex = BattleHex(2, 5);
		c.defenderHex = BattleHex(6, 5);
		c.moveFrom = BattleHex(5, 5);
		c.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(5, 4), 40, {}});
		c.seeds = 60;
		c.prepare = [this](CStack *, CStack *, const std::vector<CStack *> &)
		{
			HeroOrderState order;
			order.command = HeroCommand::CHARGE;
			order.issuedRound = battle()->getRound();
			order.passiveDivineMandate = newHorizonsPassiveDivineMandate::Policy{1,
				static_cast<uint16_t>(newHorizonsPassiveDivineMandate::Perk::KNIGHTLY_VALOR)};
			battle()->setHeroOrderState(BattleSide::ATTACKER, order);
		};
		checkCase(c);

		// Also 1-blow Swordsman with Charge+KnightlyValor + retaliation (over-refusal check)
		ContainmentCase c2 = c;
		c2.label = "S1 Charge+KnightlyValor Swordsman retal";
		c2.attacker = "core:swordsman";
		c2.attackers = 10;
		c2.seeds = 20;
		c2.bystanders.clear();
		checkCase(c2);
	}

	// 5. S2a: No Quarter (25% HP point) + Fire Shield spell / creature
	{
		ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
			{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
		// 5 Azure Dragons (5000 max HP, 25% = 1250), wounded to 1350 remaining, Fire Shield spell 30%
		ContainmentCase az;
		az.label = "S2a NoQuarter 5 AzureDragons + FireShield spell";
		az.attacker = "core:archangel";
		az.defender = "core:azureDragon";
		az.attackers = 6;
		az.defenders = 5;
		az.seeds = 300;
		az.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			woundStack(d, 3650); // 1350 HP left (25% of 5000 is 1250)
			d->addNewBonus(containmentFireShieldSpell(30));
		};
		checkCase(az);

		// 3 Swordsmen (90 max HP, 25% = 22.5) under Fire Shield spell vs 10 Swordsmen
		ContainmentCase sw;
		sw.label = "S2a NoQuarter 10 Swordsmen vs 3 Swordsmen + FireShield spell";
		sw.attacker = "core:swordsman";
		sw.defender = "core:swordsman";
		sw.attackers = 10;
		sw.defenders = 3;
		sw.seeds = 300;
		sw.prepare = [](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			d->addNewBonus(containmentFireShieldSpell(30));
		};
		checkCase(sw);

		// 10 Swordsmen vs 3 Efreet Sultans (270 max HP, 25% = 67.5), wounded to 110 HP left
		ContainmentCase ef;
		ef.label = "S2a NoQuarter 10 Swordsmen vs 3 wounded Sultans";
		ef.attacker = "core:swordsman";
		ef.defender = "core:efreetSultan";
		ef.attackers = 10;
		ef.defenders = 3;
		ef.seeds = 300;
		ef.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			woundStack(d, 160); // 110 HP left
		};
		checkCase(ef);

		// Clear Offense skill for subsequent cases
		const int off = SecondarySkill::decode(newHorizonsOffense::SKILL);
		attackerSideHero->setSecSkillLevel(SecondarySkill(off), 0, ChangeValueMode::ABSOLUTE);
		const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState()).replaceSelected({});
	}

	// 6. S2b: Rage Through Pain (50% HP step on defender) - uncoupled and coupled
	{
		for(const bool withFireShield : {false, true})
			for(const auto * striker : {"core:swordsman", "core:crusader"})
			{
				ContainmentCase rtp;
				rtp.label = std::string("S2b RageThroughPain ") + striker + (withFireShield ? " +FireShield" : " uncoupled");
				rtp.attacker = striker;
				rtp.defender = "core:swordsman";
				rtp.attackers = 10;
				rtp.defenders = 10; // 300 max HP, 50% = 150
				rtp.seeds = 300;
				rtp.prepare = [this, withFireShield](CStack *, CStack * d, const std::vector<CStack *> &)
				{
					auto & side = battle()->getSide(BattleSide::DEFENDER);
					side.bloodrageRank = 3;
					side.bloodrageCapPercent = 60;
					side.bloodragePainIncrement = 10;
					woundStack(d, 95); // 205 HP left; blow of 50-70 crosses 150 HP
					if(withFireShield)
						d->addNewBonus(containmentFireShieldSpell(30));
				};
				checkCase(rtp);
			}
		// Uncoupled Rage Through Pain where interior crosses 50% without losing a creature, while HIGH kills 1
		ContainmentCase rtpPeak;
		rtpPeak.label = "S2b RageThroughPain uncoupled peak (3 Swordsmen wounded to 55 HP)";
		rtpPeak.attacker = "core:pikeman";
		rtpPeak.defender = "core:swordsman";
		rtpPeak.attackers = 10; // dmg 10-30 * 0.85 = 8-25
		rtpPeak.defenders = 3; // 90 max HP, 50% = 45; wounded to 55 HP (2 alive, top 25 HP)
		rtpPeak.seeds = 300;
		rtpPeak.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			auto & side = battle()->getSide(BattleSide::DEFENDER);
			side.bloodrageRank = 3;
			side.bloodrageCapPercent = 60;
			side.bloodragePainIncrement = 10;
			woundStack(d, 35); // 55 HP left: 10 dmg -> 45 (2 alive, +0%), 11..24 -> 44..31 (2 alive, +10%), 25+ -> 30 (1 alive, +10%)
		};
		checkCase(rtpPeak);
	}

	// 7. S4: Ferocity with an after-hit caster (interior kill count triggers Ferocity + after-hit roll)
	{
		for(const auto * caster : {"core:unicorn", "core:thunderbird", "core:scorpicore"})
		{
			ContainmentCase f;
			f.label = std::string("S4 Ferocity + after-hit: ") + caster;
			f.attacker = caster;
			f.defender = "core:swordsman";
			f.attackers = 2;
			f.defenders = 20;
			f.seeds = 300;
			f.prepare = [](CStack * a, CStack *, const std::vector<CStack *> &)
			{
				grant(a, BonusType::FEROCITY, 1);
			};
			checkCase(f);
		}
		// Ferocity + after-hit with Fire Shield: LOW=0 kills (no Ferocity), HIGH=2 kills (defender dead, no Ferocity), interior=1 kill (Ferocity triggers + 2nd lightning bolt!)
		ContainmentCase fc;
		fc.label = "S4 Ferocity + thunderbird + FireShield (interior Ferocity + 2nd roll)";
		fc.attacker = "core:thunderbird";
		fc.defender = "core:efreetSultan";
		fc.attackers = 10; // ~88-120? Wait: 10 thunderbirds dmg 11-15 -> 110-150; 2 wounded Sultans at 150 HP total (90+60) -> LOW<60? Let's use 10 thunderbirds vs 2 wounded Sultans
		fc.defenders = 2; // 180 max HP
		fc.seeds = 300;
		fc.prepare = [this](CStack * a, CStack * d, const std::vector<CStack *> &)
		{
			grant(a, BonusType::FEROCITY, 1);
			woundStack(d, 45); // 135 HP left (top 45, bottom 90); 10 thunderbirds deal ~110-150? Wait: use 6 thunderbirds (~66-90) vs 2 Sultans wounded by 100 (80 HP left, 1 alive? No, wound by 30 -> 150 HP left: top 60, bottom 90)
		};
		// Actually 10 unicorns (dmg 18-22 -> 180-220) or 6 thunderbirds (dmg 66-90) vs 2 swordsmen? Let's use 6 thunderbirds vs 2 Sultans (wounded by 30 -> 150 HP? 66-90 kills 1 at 60..89, wipes at 150? No, 8 thunderbirds: 88-120 vs 2 wounded Sultans at 110 HP (20+90): LOW 88 kills 1, HIGH 120 wipes!).
		// Better: 6 thunderbirds (dmg 11-15 -> 66-90; vs Swordsman def 11, att 13 -> +10% -> 72-99) vs 3 Swordsmen (90 max HP) with Fire Shield spell!
		// LOW 72 -> 2 kills (1 alive, 18 HP) -> Ferocity triggers; wait we want LOW=0 kills, interior=1 kill, HIGH=2 kills (wipes)!
		// 2 Thunderbirds (att 13 vs def 11 -> 1.1x; dmg 11-15 -> 24-33) vs 2 Pikemen (10 HP each? No, 2 Archers? 2 Swordsmen = 60 HP, wounded by 30 -> 30 HP? That's 1 alive).
		// 1 Thunderbird (dmg 11-15) vs 2 Goblins (5 HP each = 10 HP)? No, 11 > 10.
		// 1 Gorgon/Thunderbird vs 2 Halberdiers (10 HP each = 20 HP): 1 Thunderbird deals 11-15 * 1.35 = 14-20! Wait: 14 kills 1, 20 wipes 2. What about LOW < 10, interior 10..19, HIGH >= 20?
		// 2 Swordsmen (dmg 5-7 -> 10-14) or 1 Thunderbird with Luck? No, 3 Pikemen? No, 1 Scorpicore (dmg 14-20, att 16 vs def 11 = 1.25 -> 17-25) vs 2 Pikemen (10 HP each, def 6 -> too high) vs 2 Centaur Captains (10 HP, def 3) vs 2 Golems (30 HP)!
		// 2 Thunderbirds (dmg 22-30, att 13 vs def 12 -> 1.05x -> 23-31) vs 2 Marksmen? No, 2 Wood Elves (15 HP each = 30 HP): LOW 23 kills 1 (1 alive), HIGH 31 wipes 2! Wait: we need LOW=0 kills -> 2x15=30, need range spanning 15 and 30 -> 1.5x spread!
		// 1 Unicorn (dmg 18-22) has small spread. 2 Pikemen have 3x spread (1-3)! 1 Thunderbird (11-15) + 10 Pikemen? No, 1 creature with 2x+ spread + after-hit cast:
		// core:mummy (dmg 3-5, Curse), core:blackKnight (dmg 15-30!! 2x spread!! Curse!), core:ghostDragon (dmg 25-50!! 2x spread!! Aging!).
		// YES! 1 Black Knight (dmg 15-30, att 16 vs def 11 -> 1.25x -> 18-37) vs 2 Swordsmen (30 HP each? No, 2 Iron Golems? 2 Halberdiers? 2 Pikemen? 2 Wolf Raiders? 2 Orc Chieftains = 20 HP each, def 4 -> 1.6x -> 24-48):
		// 1 Black Knight (att 16 vs Swordsman def 11 -> 1.25x -> 18-37) vs 2 Marksmen? No, 2 Dwarves (20 HP each, def 7 -> 1.45x -> 21-43; wound top by 0 -> 40 HP total: LOW 21 kills 1, HIGH 43 wipes 2)!
		// What about 1 Black Knight (att 16 vs Iron Golem def 10 -> 1.3x -> 19-39) vs 2 Wood Elves (15 HP each, def 5 -> 1.55x -> 23-46) vs 2 Dwarves (20 HP, def 7 -> 21-43):
		// To get LOW < 1 unit HP AND HIGH >= 2 unit HP: need unit HP between LOW and HIGH/2, i.e. 19 < HP <= 19.5 -> 20 HP with 1 Black Knight vs 2 Battle Dwarves (20 HP, def 7): 15*1.45=21. Wait: against def 14 (e.g. Swordsman? No, Crusader def 12 -> 1.2x -> 18-36):
		// 2 units of 20 HP with def 14 (e.g. 2 Zombies = 20 HP, grant +8 def -> 18-36): LOW=18 (0 kills!), interior=20..35 (1 kill, 1 alive -> Ferocity triggers + 2nd Curse roll!), HIGH=36? Need >=40 -> grant +0 def? Wait: 15-30 has ratio 2.0, so 15*f < H and 30*f >= 2*H is IMPOSSIBLE (since 2*15*f = 30*f < 2*H)!
		// Unless top unit is wounded by 1 HP! If 2 units of 20 HP, top wounded by 2 HP (18 + 20 = 38 HP total): LOW=18 (kills top? No, wound top by 0, bottom has 20, need 19..38 -> 18 kills 0, 20..37 kills 1 -> Ferocity triggers, 38..39 wipes 2)!
		// Let's check: 2 units of 20 HP, top wounded by 1 HP -> 19 + 20 = 39 HP total. With dmg 18..40 (ratio > 2.1, e.g. 1 Black Knight + Luck? Or 1 Ghost Dragon 25-50? Wait: ratio 2.0 -> 18..36 cannot span 19 AND 39! Need ratio > 2.0, e.g. 1 Wyvern Monarch (18-22) no, 1 Scorpicore no, 1 Zombie Lord (2-3), 1 Mummy (3-5) -> ratio 1.67, 1 Ice Elemental (3-7 -> ratio 2.33!!)).
		// BINGO!! core:iceElemental has damage 3-7 (ratio 2.33) AND Freezing Touch after-hit roll!
		// 4 Ice Elementals (dmg 12-28) vs 2 Archers (10 HP each = 20 HP) with Fire Shield spell!
		// Wait: 4 Ice Elementals: att 8 vs Archer def 4 -> 1.2x -> dmg 14..33 (Wait: 14 > 10).
		// 3 Ice Elementals (dmg 9-21) vs 2 Archers (10 HP each = 20 HP, def 4 -> 1.2x -> 10..25).
		// 3 Ice Elementals (dmg 9-21) vs 2 Swordsmen (def 11 -> 0.925x -> 8..19) -> wound 2nd? No, vs 2 Pikemen (10 HP each, def 6 -> 1.1x -> 9..23!!):
		// LOW = 9 (0 kills -> NO Ferocity!), interior 10..19 (1 kill, 1 alive -> Ferocity TRIGGERS -> 2nd Freezing Touch!), HIGH = 23 (2 kills, wiped -> NO Ferocity!)!
		fc.attacker = "core:iceElemental";
		fc.defender = "core:pikeman";
		fc.attackers = 3;
		fc.defenders = 2;
		fc.seeds = 300;
		fc.prepare = [](CStack * a, CStack * d, const std::vector<CStack *> &)
		{
			grant(a, BonusType::FEROCITY, 1);
			d->addNewBonus(containmentFireShieldSpell(30));
		};
		checkCase(fc);
	}

	// 8. S5: Share victims with returning damage (Reprisal / Bulwark / Fire Shield on bystander)
	{
		// (a) Green Dragon breath hitting Swordsman (retaliates!) with Arcane Reprisal bystander behind it
		// Because coupled is false (bystander not checked), BOTH_HIGH is never walked -> taken exceeds shown!
		ContainmentCase s5a;
		s5a.label = "S5a GreenDragon breath + ArcaneReprisal behind (retal)";
		s5a.attacker = "core:greenDragon";
		s5a.defender = "core:swordsman";
		s5a.attackers = 2;
		s5a.defenders = 30;
		s5a.attackerHex = BattleHex(5, 5);
		s5a.defenderHex = BattleHex(6, 5);
		s5a.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(7, 5), 30,
			[this](CStack * b) { armReprisal(b, 15); }});
		s5a.seeds = 300;
		checkCase(s5a);

		// (b) Green Dragon + Vampirism hitting Swordsman with Efreet Sultan bystander behind it (walkWatchHit before shares)
		ContainmentCase s5c;
		s5c.label = "S5b GreenDragon+Vampirism + EfreetSultan behind";
		s5c.attacker = "core:greenDragon";
		s5c.defender = "core:swordsman";
		s5c.attackers = 3;
		s5c.defenders = 30;
		s5c.attackerHex = BattleHex(5, 5);
		s5c.defenderHex = BattleHex(6, 5);
		s5c.bystanders.push_back({BattleSide::DEFENDER, "core:efreetSultan", BattleHex(7, 5), 10, {}});
		s5c.seeds = 300;
		s5c.prepare = [this](CStack * a, CStack *, const std::vector<CStack *> &)
		{
			a->addNewBonus(containmentVampirismSpell(4000));
			woundStack(a, 150);
		};
		checkCase(s5c);
	}

	// 9. S7: Lucky Recovery (Sylvan Luck heal before Fire Shield) + Fire Shield
	{
		fortune = Fortune::LUCKY;
		for(const auto * striker : {"core:swordsman", "core:crusader"})
			for(const bool noRetal : {false, true})
			{
				ContainmentCase lr;
				lr.label = std::string("S7 LuckyRecovery + FireShield: ") + striker + (noRetal ? " noRetal" : " retal");
				lr.attacker = striker;
				lr.defender = "core:efreetSultan";
				lr.attackers = 10;
				lr.defenders = 10;
				lr.seeds = 300;
				lr.prepare = [this, noRetal](CStack * a, CStack * d, const std::vector<CStack *> &)
				{
					auto & sl = battle()->getSide(BattleSide::ATTACKER).sylvanLuck;
					sl.luckyRecovery = true;
					sl.tactics.enabled = false;
					grant(d, BonusType::NO_LUCK);
					if(noRetal)
						blockRetaliation(a);
					woundStack(a, a->getMaxHealth() * 2 + 10);
				};
				checkCase(lr);
			}
		fortune = Fortune::NONE;
	}

	// 10. Life Drain / Vampirism with and without Fire Shield
	for(const bool withBurn : {false, true})
	{
		ContainmentCase vd;
		vd.label = std::string("LifeDrain VampireLord") + (withBurn ? " +FireShield" : " plain");
		vd.attacker = "core:vampireLord";
		vd.defender = withBurn ? "core:efreetSultan" : "core:swordsman";
		vd.attackers = 10;
		vd.defenders = 15;
		vd.seeds = 300;
		vd.prepare = [this](CStack * a, CStack *, const std::vector<CStack *> &)
		{
			woundStack(a, a->getMaxHealth() * 2 + 15);
		};
		checkCase(vd);
	}

	// 11. Counterfire (1-shot and 2-shot shooters)
	{
		const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
		ASSERT_GE(archery, 0);
		defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
		for(const auto * shooter : {"core:archer", "core:marksman"})
		{
			ContainmentCase cf;
			cf.label = std::string("Counterfire: ") + shooter + " vs marksman";
			cf.attacker = shooter;
			cf.defender = "core:marksman";
			cf.attackers = 15;
			cf.defenders = 15;
			cf.ranged = true;
			cf.seeds = 20;
			checkCase(cf);
		}
		defenderSideHero->setSecSkillLevel(SecondarySkill(archery), 0, ChangeValueMode::ABSOLUTE);
		const_cast<newHorizonsHeroes::PerkState &>(defenderSideHero->getPerkState()).replaceSelected({});
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
}

TEST_F(EngagementContainmentSweepTest, StormHeraldAndRebirthShapes)
{
	const auto t0 = std::chrono::steady_clock::now();
	ASSERT_NO_FATAL_FAILURE(startWithCustomHero("core:aenain", 20));
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();

	// S3: Storm Herald shooting Arcane-Reprisal-inspired Titans with Counterfire (wounded so interior leaves 3 Titans alive while HIGH kills 1)
	{
		ContainmentCase s3;
		s3.label = "S3 StormHerald vs inspired wounded Titans + Counterfire";
		s3.attacker = "core:stormElemental";
		s3.defender = "core:titan";
		s3.attackers = 20;
		s3.defenders = 3;
		s3.ranged = true;
		s3.seeds = 300;
		s3.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			woundStack(d, 220); // top Titan has 80 HP left; 20 Storm Elementals deal ~40-160 crossing 80 HP
			armReprisal(d, 10);
		};
		checkCase(s3);
	}

	// S5: Storm Herald JUMP hitting a bystander with Arcane Reprisal
	{
		ContainmentCase s5j;
		s5j.label = "S5 StormHerald JUMP -> ArcaneReprisal bystander";
		s5j.attacker = "core:stormElemental";
		s5j.defender = "core:swordsman";
		s5j.attackers = 20;
		s5j.defenders = 30;
		s5j.ranged = true;
		s5j.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(12, 4), 30,
			[this](CStack * b) { armReprisal(b, 15); }});
		s5j.seeds = 300;
		checkCase(s5j);
	}

	// S6a: Rebirth among JUMP targets (2-shot Storm Elemental shooting Swordsman beside wounded 1-count Phoenix)
	{
		ContainmentCase s6j;
		s6j.label = "S6a StormHerald 2-shot JUMP -> wounded Phoenix Rebirth";
		s6j.attacker = "core:stormElemental";
		s6j.defender = "core:swordsman";
		s6j.attackers = 30;
		s6j.defenders = 40;
		s6j.ranged = true;
		s6j.bystanders.push_back({BattleSide::DEFENDER, "core:phoenix", BattleHex(12, 4), 1,
			[this](CStack * p) { woundStack(p, p->getAvailableHealth() - 5); }});
		s6j.seeds = 20;
		s6j.prepare = [](CStack * a, CStack *, const std::vector<CStack *> &)
		{
			grant(a, BonusType::ADDITIONAL_ATTACK, 1);
		};
		checkCase(s6j);
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
}

TEST_F(EngagementContainmentSweepTest, CleaveRebirthShape)
{
	const auto t0 = std::chrono::steady_clock::now();
	enableCleave = true;
	startGame();
	const int offense = SecondarySkill::decode(newHorizonsOffense::SKILL);
	ASSERT_GE(offense, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(offense), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({newHorizonsOffense::SKILL, "new-horizons:offense.shockAssault"});
	attackerSideHero->applyPerkSelection({newHorizonsOffense::SKILL, newHorizonsOffense::CLEAVE});
	startBattle();
	beginCombat();

	// S6b: Rebirth among Cleave targets (Crusader kills 1 Pikeman, Cleave kills wounded 1 Phoenix -> Phoenix raises -> blow 2 / Cleave)
	{
		ContainmentCase s6c;
		s6c.label = "S6b Cleave -> wounded Phoenix Rebirth";
		s6c.attacker = "core:crusader";
		s6c.defender = "core:pikeman";
		s6c.attackers = 10;
		s6c.defenders = 1;
		s6c.bystanders.push_back({BattleSide::DEFENDER, "core:phoenix", BattleHex(5, 4), 1,
			[this](CStack * p) { woundStack(p, p->getAvailableHealth() - 5); }});
		s6c.seeds = 20;
		checkCase(s6c);
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
}

TEST_F(EngagementContainmentSweepTest, ProtectRedirectShapes)
{
	const auto t0 = std::chrono::steady_clock::now();
	useHistoricalOrders = true;
	startGame();
	startBattle();
	beginCombat();

	// Protect redirects: ordinary protector and Efreet Sultan protector
	for(const auto * prot : {"core:swordsman", "core:efreetSultan"})
	{
		ContainmentCase pr;
		pr.label = std::string("Protect redirect: ") + prot;
		pr.attacker = "core:swordsman";
		pr.defender = "core:swordsman";
		pr.attackers = 25;
		pr.defenders = 10;
		pr.bystanders.push_back({BattleSide::DEFENDER, prot, BattleHex(5, 4), 5, {}});
		pr.seeds = std::string_view(prot) == "core:efreetSultan" ? 300 : 20;
		pr.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> & bs)
		{
			HeroOrderState state;
			state.command = HeroCommand::PROTECT;
			state.issuedRound = battle()->getRound();
			state.primaryTargetUnitId = bs.front()->unitId();
			state.secondaryTargetUnitId = d->unitId();
			battle()->setHeroOrderState(BattleSide::DEFENDER, state);
		};
		checkCase(pr);
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
}

TEST_F(EngagementContainmentSweepTest, ShippedCreatureSweep)
{
	const auto t0 = std::chrono::steady_clock::now();
	startGame();
	startBattle();
	beginCombat();

	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special)
			continue;
		const auto name = creature->getJsonKey();
		const bool shooter = creature->hasBonusOfType(BonusType::SHOOTER);

		for(const auto * partner : {"core:swordsman", "core:marksman"})
		{
			ContainmentCase c;
			c.label = name + " strikes " + partner;
			c.attacker = name.c_str();
			c.defender = partner;
			c.seeds = 20;
			checkCase(c);
		}
		{
			ContainmentCase c;
			c.label = "swordsman strikes " + name;
			c.attacker = "core:swordsman";
			c.defender = name.c_str();
			c.seeds = 20;
			checkCase(c);
		}
		if(shooter)
		{
			ContainmentCase c;
			c.label = name + " shoots marksman";
			c.attacker = name.c_str();
			c.defender = "core:marksman";
			c.ranged = true;
			c.seeds = 20;
			checkCase(c);
		}
		{
			ContainmentCase c;
			c.label = name + " moves and strikes";
			c.attacker = name.c_str();
			c.defender = "core:swordsman";
			c.attackerHex = BattleHex(2, 5);
			c.defenderHex = BattleHex(6, 5);
			c.moveFrom = BattleHex(5, 5);
			c.seeds = 20;
			checkCase(c);
		}
		{
			ContainmentCase c;
			c.label = name + " beside bystanders";
			c.attacker = name.c_str();
			c.defender = "core:swordsman";
			c.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(6, 5).copyToNorthWest(), 50, {}});
			c.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(6, 5).copyToEast(), 50, {}});
			c.bystanders.push_back({BattleSide::ATTACKER, "core:swordsman", BattleHex(5, 5).copyToSouthEast(), 50, {}});
			c.seeds = 20;
			checkCase(c);
		}
		if(shooter)
		{
			ContainmentCase c;
			c.label = name + " shoots beside bystanders";
			c.attacker = name.c_str();
			c.defender = "core:swordsman";
			c.ranged = true;
			c.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(12, 5).copyToNorthWest(), 50, {}});
			c.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(12, 5).copyToEast(), 50, {}});
			c.seeds = 20;
			checkCase(c);
		}
		// Small defender (thinned)
		{
			ContainmentCase c;
			c.label = name + " vs small swordsman";
			c.attacker = name.c_str();
			c.defender = "core:swordsman";
			c.attackers = 10;
			c.defenders = 5;
			c.seeds = 20;
			checkCase(c);
		}
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
}

TEST_F(EngagementContainmentSweepTest, TrainedHeroesCreatureSweep)
{
	const auto t0 = std::chrono::steady_clock::now();
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsCombatSkills::BASTION_PERK_ID}));
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"entrench", "preEmptiveStrike"}));
	startBattle();
	beginCombat();

	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special)
			continue;
		const auto name = creature->getJsonKey();
		const bool shooter = creature->hasBonusOfType(BonusType::SHOOTER);
		{
			ContainmentCase c;
			c.label = "trained: " + name + " strikes swordsman";
			c.attacker = name.c_str();
			c.defender = "core:swordsman";
			c.seeds = 20;
			checkCase(c);
		}
		{
			ContainmentCase c;
			c.label = "trained: swordsman strikes " + name;
			c.attacker = "core:swordsman";
			c.defender = name.c_str();
			c.seeds = 20;
			checkCase(c);
		}
		if(shooter)
		{
			ContainmentCase c;
			c.label = "trained: " + name + " shoots marksman";
			c.attacker = name.c_str();
			c.defender = "core:marksman";
			c.ranged = true;
			c.seeds = 20;
			checkCase(c);
		}
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
}
