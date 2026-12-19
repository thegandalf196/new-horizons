/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "HistoricalOrderFixture.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/ArcaneInspiration.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/CObstacleInstance.h"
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
	bool skirmish = false;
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
	bool enableHeroCommands = false;
	bool useHistoricalOrders = false;
	static constexpr int32_t sweepObstacleId = 7001;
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
		else if(enableHeroCommands)
		{
			const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
			loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, file["combat"]["heroCommands"]);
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

	void placeObstacle(SpellID spell, const std::string & trigger, BattleHex hex, int minimalDamage = 60)
	{
		SpellCreatedObstacle obstacle;
		obstacle.uniqueID = sweepObstacleId;
		obstacle.ID = spell;
		obstacle.trigger = trigger.empty() ? SpellID(SpellID::NONE) : SpellID(SpellID::decode(trigger));
		obstacle.pos = hex;
		obstacle.casterSide = BattleSide::DEFENDER;
		obstacle.turnsRemaining = 3;
		obstacle.spellLevel = 1;
		obstacle.casterSpellPower = 1;
		obstacle.casterPowerDivisor = 1;
		obstacle.minimalDamage = minimalDamage;
		obstacle.damageSnapshot = true;
		obstacle.passable = true;
		obstacle.trap = false;
		obstacle.hidden = false;
		obstacle.removeOnTrigger = false;
		obstacle.customSize.insert(hex);
		BattleObstaclesChanged packet;
		packet.battleID = BattleID(0);
		packet.change = ObstacleChanges(sweepObstacleId, BattleChanges::EOperation::ADD);
		obstacle.toInfo(packet.change);
		gameHandler->sendAndApply(packet);
	}

	void clearObstacle()
	{
		if(!battle()->battleGetObstacleByID(sweepObstacleId))
			return;
		BattleObstaclesChanged packet;
		packet.battleID = BattleID(0);
		packet.change = ObstacleChanges(sweepObstacleId, BattleChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(packet);
	}

	PlacedStacks placeCase(const ContainmentCase & spec)
	{
		PlacedStacks placed;
		const bool afar = spec.ranged || spec.skirmish;
		const auto attackerId = creatureByName(spec.attacker);
		int rangedDist = 10;
		if(afar && !spec.attackerHex.isValid())
		{
			if(const auto * cr = attackerId.toCreature())
				if(const auto lim = cr->getBonus(Selector::type()(BonusType::LIMITED_SHOOTING_RANGE)); lim && lim->val > 0)
					rangedDist = std::clamp<int>(lim->val, 2, 10);
		}
		const BattleHex dHex = spec.defenderHex.isValid() ? spec.defenderHex : BattleHex(afar ? 12 : 6, 5);
		const BattleHex aHex = spec.attackerHex.isValid() ? spec.attackerHex : BattleHex(afar ? (12 - rangedDist) : 5, 5);
		placed.attacker = addStack(BattleSide::ATTACKER, attackerId, aHex, spec.attackers);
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
		if(spec.skirmish)
		{
			if(!spec.moveFrom.isValid() || !battle()->battleCanSkirmisherAttackFromHex(attacker, defender->getPosition(), spec.moveFrom))
			{
				reachable = false;
				return {};
			}
			const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[spec.moveFrom.toInt()]);
			battle::engagement::Leg leg;
			leg.from = spec.moveFrom;
			leg.distance = distance;
			return battle::engagement::skirmishEngagement(*battle(), *attacker, *defender, leg);
		}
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
			if(spec.skirmish)
			{
				battle()->activeStack = placed.attacker->unitId();
				auto action = BattleAction::makeMeleeAttack(placed.attacker, placed.defender->getPosition(), spec.moveFrom, false);
				action.archerySkirmisherAttack = true;
				ok = gameHandler->battles->makePlayerBattleAction(BattleID(0),
					battle()->sideToPlayer(placed.attacker->unitSide()), action);
			}
			else if(spec.ranged)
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
		// Ferocity + after-hit with Fire Shield: LOW=0 kills (no Ferocity), interior=1 kill
		// (Ferocity triggers + 2nd Freezing Touch roll), HIGH=2 kills (defender wiped, no Ferocity).
		ContainmentCase fc;
		fc.label = "S4 Ferocity + iceElemental + FireShield (interior Ferocity + 2nd roll)";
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

	// 12. Additional health-fraction cases (No Quarter lethal HIGH, Blood Scent, Executioner, Veteran Cohesion)
	{
		// No Quarter with defender dying at HIGH (12 Swordsmen vs 3 Swordsmen + FireShield spell:
		// LOW leaves >= 25%, interior < 25%, HIGH kills all 3)
		ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
			{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
		ContainmentCase nqKill;
		nqKill.label = "HealthFrac NoQuarter lethal HIGH (12 Swordsmen vs 3 Swordsmen + FireShield)";
		nqKill.attacker = "core:swordsman";
		nqKill.defender = "core:swordsman";
		nqKill.attackers = 12;
		nqKill.defenders = 3;
		nqKill.seeds = 300;
		nqKill.prepare = [](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			d->addNewBonus(containmentFireShieldSpell(30));
		};
		checkCase(nqKill);
		const int off = SecondarySkill::decode(newHorizonsOffense::SKILL);
		attackerSideHero->setSecSkillLevel(SecondarySkill(off), 0, ChangeValueMode::ABSOLUTE);
		const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState()).replaceSelected({});

		// Blood Scent (<50% HP on defender, 2-blow Crusader crossing 50% on blow 1)
		ContainmentCase bs;
		bs.label = "HealthFrac BloodScent 2-blow Crusader crossing 50%";
		bs.attacker = "core:crusader";
		bs.defender = "core:swordsman";
		bs.attackers = 10;
		bs.defenders = 10;
		bs.seeds = 300;
		bs.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			auto & side = battle()->getSide(BattleSide::ATTACKER);
			side.bloodrageRank = 3;
			side.bloodrageCapPercent = 60;
			side.bloodrageLowHealthIncrement = 10;
			woundStack(d, 90);
		};
		checkCase(bs);

		// Executioner (<40% total HP on defender, 2-blow Crusader crossing 40% on blow 1)
		ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "offense", {"executioner"}));
		ContainmentCase ex;
		ex.label = "HealthFrac Executioner 2-blow Crusader crossing 40%";
		ex.attacker = "core:crusader";
		ex.defender = "core:swordsman";
		ex.attackers = 10;
		ex.defenders = 10;
		ex.seeds = 300;
		ex.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> &) { woundStack(d, 120); };
		checkCase(ex);
		attackerSideHero->setSecSkillLevel(SecondarySkill(off), 0, ChangeValueMode::ABSOLUTE);
		const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState()).replaceSelected({});

		// Veteran Cohesion (Discipline perk, defender crossing 50% start HP)
		ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "discipline", {"steadfast", "veteranCohesion"}));
		ContainmentCase vc;
		vc.label = "HealthFrac VeteranCohesion 2-blow Crusader crossing 50%";
		vc.attacker = "core:crusader";
		vc.defender = "core:swordsman";
		vc.attackers = 10;
		vc.defenders = 10;
		vc.seeds = 300;
		vc.prepare = [this](CStack *, CStack * d, const std::vector<CStack *> &) { woundStack(d, 90); };
		checkCase(vc);
		const int disc = SecondarySkill::decode("new-horizons:discipline");
		defenderSideHero->setSecSkillLevel(SecondarySkill(disc), 0, ChangeValueMode::ABSOLUTE);
		const_cast<newHorizonsHeroes::PerkState &>(defenderSideHero->getPerkState()).replaceSelected({});
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
	EXPECT_GE(tally.described, 30);
	EXPECT_EQ(tally.failedCases, 0);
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

	// Described non-Rebirth, uncoupled Storm Herald JUMP
	{
		ContainmentCase jumpOk;
		jumpOk.label = "StormHerald described JUMP -> plain bystander";
		jumpOk.attacker = "core:stormElemental";
		jumpOk.defender = "core:swordsman";
		jumpOk.attackers = 20;
		jumpOk.defenders = 30;
		jumpOk.ranged = true;
		jumpOk.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(12, 4), 30, {}});
		jumpOk.seeds = 60;
		checkCase(jumpOk);
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
	EXPECT_EQ(tally.described, 1);
	EXPECT_EQ(tally.refused["Storm Herald in a coupled engagement"], 2);
	EXPECT_EQ(tally.notShown[battle::engagement::RISES_AGAIN], 1);
	EXPECT_EQ(tally.failedCases, 0);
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

	// Described non-Rebirth Cleave
	{
		ContainmentCase cleaveOk;
		cleaveOk.label = "Cleave described -> plain bystander";
		cleaveOk.attacker = "core:crusader";
		cleaveOk.defender = "core:pikeman";
		cleaveOk.attackers = 10;
		cleaveOk.defenders = 1;
		cleaveOk.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(5, 4), 10, {}});
		cleaveOk.seeds = 60;
		checkCase(cleaveOk);
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
	EXPECT_EQ(tally.described, 1);
	EXPECT_EQ(tally.notShown[battle::engagement::RISES_AGAIN], 1);
	EXPECT_EQ(tally.failedCases, 0);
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
	EXPECT_EQ(tally.described, 2);
	EXPECT_EQ(tally.failedCases, 0);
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
	EXPECT_GT(tally.described, 900);
	EXPECT_EQ(tally.failedCases, 0);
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
	EXPECT_GT(tally.described, 300);
	EXPECT_EQ(tally.failedCases, 0);
}

TEST_F(EngagementContainmentSweepTest, ExtendedDescribedShapes)
{
	const auto t0 = std::chrono::steady_clock::now();
	enableHeroCommands = true;
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"skirmisher"}));
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"overwatch"}));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsArmorer::LAST_STAND_PERK_ID}));
	startBattle();
	beginCombat();

	// 1. Path obstacle killing a Rebirth unit (Phoenix landing on Land Mine) -> RISES_AGAIN (not shown)
	{
		placeObstacle(SpellID::LAND_MINE, "core:landMineTrigger", BattleHex(9, 5), 60);
		ContainmentCase phoenixMine;
		phoenixMine.label = "Path LandMine kills Phoenix on landing -> RISES_AGAIN";
		phoenixMine.attacker = "core:phoenix";
		phoenixMine.defender = "core:swordsman";
		phoenixMine.attackers = 1;
		phoenixMine.defenders = 20;
		phoenixMine.attackerHex = BattleHex(5, 5);
		phoenixMine.defenderHex = BattleHex(10, 5);
		phoenixMine.moveFrom = BattleHex(9, 5);
		phoenixMine.seeds = 20;
		phoenixMine.prepare = [this](CStack * a, CStack *, const std::vector<CStack *> &)
		{
			woundStack(a, a->getAvailableHealth() - 5);
		};
		checkCase(phoenixMine);
		clearObstacle();
	}

	// 2. Surviving unit moving through Fire Wall (described, seeded containment)
	{
		placeObstacle(SpellID::FIRE_WALL, "core:fireWallTrigger", BattleHex(6, 5), 60);
		ContainmentCase fireWallSurvive;
		fireWallSurvive.label = "Path FireWall surviving Swordsmen";
		fireWallSurvive.attacker = "core:swordsman";
		fireWallSurvive.defender = "core:swordsman";
		fireWallSurvive.attackers = 10;
		fireWallSurvive.defenders = 20;
		fireWallSurvive.attackerHex = BattleHex(5, 5);
		fireWallSurvive.defenderHex = BattleHex(10, 5);
		fireWallSurvive.moveFrom = BattleHex(9, 5);
		fireWallSurvive.seeds = 60;
		checkCase(fireWallSurvive);
		clearObstacle();
	}

	// 3. Overwatch shooter firing along the approach path (described, seeded containment)
	{
		ContainmentCase ow;
		ow.label = "Path Overwatch shooter on approach";
		ow.attacker = "core:swordsman";
		ow.defender = "core:swordsman";
		ow.attackers = 10;
		ow.defenders = 20;
		ow.attackerHex = BattleHex(5, 5);
		ow.defenderHex = BattleHex(10, 5);
		ow.moveFrom = BattleHex(9, 5);
		ow.bystanders.push_back({BattleSide::DEFENDER, "core:archer", BattleHex(14, 2), 20, [this](CStack * shooter)
		{
			spend(shooter, [this](battle::CUnitState & state)
			{
				state.battlecraftOverwatchReadyRound = battle()->getRound();
				state.battlecraftOverwatchUsedRound = -1;
				state.shots.reset();
			});
		}});
		ow.seeds = 60;
		checkCase(ow);
	}

	// 4. Skirmisher move-and-shoot (plain target + Counterfire target from leg.from)
	{
		ContainmentCase skPlain;
		skPlain.label = "Skirmisher move-and-shoot plain";
		skPlain.attacker = "core:marksman";
		skPlain.defender = "core:swordsman";
		skPlain.attackers = 15;
		skPlain.defenders = 20;
		skPlain.skirmish = true;
		skPlain.attackerHex = BattleHex(3, 5);
		skPlain.moveFrom = BattleHex(5, 5);
		skPlain.seeds = 60;
		checkCase(skPlain);

		const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
		ASSERT_GE(archery, 0);
		defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});

		ContainmentCase skCf;
		skCf.label = "Skirmisher move-and-shoot vs Counterfire";
		skCf.attacker = "core:marksman";
		skCf.defender = "core:marksman";
		skCf.attackers = 15;
		skCf.defenders = 15;
		skCf.skirmish = true;
		skCf.attackerHex = BattleHex(3, 5);
		skCf.moveFrom = BattleHex(5, 5);
		skCf.seeds = 60;
		checkCase(skCf);

		defenderSideHero->setSecSkillLevel(SecondarySkill(archery), 0, ChangeValueMode::ABSOLUTE);
	}

	// 5. Armorer Last Stand (lethal clamp to 1 HP + mid-engagement Defend stance)
	{
		ContainmentCase ls;
		ls.label = "Armorer LastStand 2-blow Crusader vs small Swordsmen";
		ls.attacker = "core:crusader";
		ls.defender = "core:swordsman";
		ls.attackers = 10;
		ls.defenders = 3;
		ls.seeds = 60;
		checkCase(ls);
	}

	// 6. Hero Order BRACE
	{
		ContainmentCase brace;
		brace.label = "HeroOrder BRACE vs moving Swordsmen";
		brace.attacker = "core:swordsman";
		brace.defender = "core:swordsman";
		brace.attackers = 10;
		brace.defenders = 20;
		brace.attackerHex = BattleHex(5, 5);
		brace.defenderHex = BattleHex(10, 5);
		brace.moveFrom = BattleHex(9, 5);
		brace.seeds = 60;
		brace.prepare = [this](CStack *, CStack *, const std::vector<CStack *> &)
		{
			HeroOrderState state;
			state.command = HeroCommand::BRACE;
			state.issuedRound = battle()->getRound();
			battle()->setHeroOrderState(BattleSide::DEFENDER, state);
		};
		checkCase(brace);
	}

	// 7. First Strike (BlowRole::FIRST_STRIKE)
	{
		ContainmentCase fs;
		fs.label = "FirstStrike defender strikes before attacker";
		fs.attacker = "core:swordsman";
		fs.defender = "core:swordsman";
		fs.attackers = 10;
		fs.defenders = 10;
		fs.seeds = 60;
		fs.prepare = [](CStack *, CStack * d, const std::vector<CStack *> &)
		{
			grant(d, BonusType::FIRST_STRIKE, 1);
		};
		checkCase(fs);
	}

	// 8. Rain of Arrows (ShareKind::RAIN)
	{
		const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
		ASSERT_GE(archery, 0);
		attackerSideHero->setSecSkillLevel(SecondarySkill(archery), 0, ChangeValueMode::ABSOLUTE);
		const_cast<newHorizonsHeroes::PerkState &>(attackerSideHero->getPerkState()).replaceSelected({});
		ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"targetCaller", "highArc", "rainOfArrows"}));
		ContainmentCase rain;
		rain.label = "RainOfArrows marksman with adjacent enemy bystander";
		rain.attacker = "core:marksman";
		rain.defender = "core:swordsman";
		rain.attackers = 20;
		rain.defenders = 30;
		rain.ranged = true;
		rain.bystanders.push_back({BattleSide::DEFENDER, "core:swordsman", BattleHex(12, 4), 30, {}});
		rain.seeds = 60;
		checkCase(rain);
	}

	// 9. Positive and Negative Luck (Fortune::LUCKY / Fortune::UNLUCKY)
	for(const auto f : {Fortune::LUCKY, Fortune::UNLUCKY})
	{
		fortune = f;
		ContainmentCase lk;
		lk.label = f == Fortune::LUCKY ? "Fortune LUCKY melee" : "Fortune UNLUCKY melee";
		lk.attacker = "core:swordsman";
		lk.defender = "core:swordsman";
		lk.attackers = 10;
		lk.defenders = 30;
		lk.seeds = 60;
		checkCase(lk);
	}
	fortune = Fortune::NONE;

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
	EXPECT_EQ(tally.notShown[battle::engagement::RISES_AGAIN], 1);
	EXPECT_EQ(tally.described, 10);
	EXPECT_EQ(tally.failedCases, 0);
}

TEST_F(EngagementContainmentSweepTest, RelentlessBarrageShape)
{
	const auto t0 = std::chrono::steady_clock::now();
	ASSERT_NO_FATAL_FAILURE(startWithCustomHero("core:valeska", 1));
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();

	for(const auto * target : {"core:swordsman", "core:marksman"})
	{
		ContainmentCase rb;
		rb.label = std::string("RelentlessBarrage archer vs ") + target;
		rb.attacker = "core:archer";
		rb.defender = target;
		rb.attackers = 30;
		rb.defenders = 20;
		rb.ranged = true;
		rb.seeds = 60;
		checkCase(rb);
	}

	const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::cerr << tally.summary(elapsed);
	EXPECT_EQ(tally.described, 2);
	EXPECT_EQ(tally.failedCases, 0);
}
