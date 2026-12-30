/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"
#include "../../OriginalDataRequirement.h"

#include "../../../lib/GameLibrary.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/entities/hero/CHeroClass.h"
#include "../../../lib/entities/hero/CHeroClassHandler.h"
#include "../../../lib/entities/hero/ChampionClasses.h"
#include "../../../lib/entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/EstatesRecruitmentQuote.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../lib/texts/CGeneralTextHandler.h"

#include <cstdlib>

/// Every passive of a champion class that the game has changes the number that its text names.

namespace
{
using namespace newHorizonsHeroes;

JsonNode heroRules()
{
	return JsonNode(JsonPath::builtin("config/newHorizonsHeroes"));
}

struct Champion
{
	HeroClassID heroClass;
	int level = 0;
	ChampionClass definition;
};

/// All champion classes by id, as heroes get them.
std::map<std::string, Champion> champions()
{
	std::map<std::string, Champion> result;
	const auto rules = heroRules();
	for(const auto & heroClass : LIBRARY->heroclassesh->objects)
		if(const auto pair = championClassRules(resolveHeroRules(rules, heroClass->getId())["championClasses"]))
			for(const auto & entry : pair->classes)
				result[entry.id] = {heroClass->getId(), pair->level, entry};
	return result;
}
}

class ChampionPassiveTest : public ReworkedArtifactFixture
{
protected:
	const CStack * swordsman = nullptr;
	const CStack * archer = nullptr;
	const CStack * skeleton = nullptr;
	const CStack * enemySwordsman = nullptr;

	void mapLoaded(CMap * loaded) override
	{
		ReworkedArtifactFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroRules());
	}

	/// The attacking hero gets the base class whose champion is asked for, and no champion class yet.
	void prepare(const std::string & id)
	{
		startGame();
		const auto known = champions();
		ASSERT_TRUE(known.contains(id));
		attackerSideHero->replaceCapturedPrimaryGrowthRules(resolveHeroRules(heroRules(), known.at(id).heroClass));
		startBattle();
		swordsman = own("core:swordsman");
		archer = own("core:archer", 1);
		skeleton = own("core:skeleton", 2);
		enemySwordsman = enemy("core:swordsman");
	}

	void choose(const std::string & id) { attackerSideHero->restoreChampionClass(id); battle()->nodeHasChanged(); }

	/// The number without and with the champion class.
	template<typename Measure> std::pair<double, double> compare(const std::string & id, const Measure & measure)
	{
		choose("");
		const double before = measure();
		choose(id);
		return {before, measure()};
	}

	template<typename Measure> void expectAdded(const std::string & id, const Measure & measure, double added, const char * what)
	{
		const auto [before, after] = compare(id, measure);
		EXPECT_NEAR(after - before, added, 0.001) << id << ": " << what;
	}

	template<typename Measure> void expectPercent(const std::string & id, const Measure & measure, double percent, const char * what, double tolerance = 0.6)
	{
		const auto [before, after] = compare(id, measure);
		ASSERT_GT(before, 0) << id << ": " << what;
		EXPECT_NEAR(100 * after / before - 100, percent, tolerance) << id << ": " << what;
	}

	auto dealt(const CStack * attacker, const CStack * target, bool ranged = false)
	{
		return [this, attacker, target, ranged] { return damage(attacker, target, ranged); };
	}

	auto spellDealt(const char * spell, const CStack * target)
	{
		return [this, spell, target] { return spellDamage(spell, attackerSideHero, target); };
	}

	/// Damage of a spell of the hero as the cast itself applies it, effectiveness included.
	auto castDamage(const char * spell, const CStack * target)
	{
		return [this, spell, target]
		{
			spells::BattleCast parameters(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::decode(spell)).toSpell());
			return parameters.mechanicsForTarget({spells::Destination(target)})->adjustEffectValue(target);
		};
	}

	auto cost(const char * spell, const CGHeroInstance * hero)
	{
		return [this, spell, hero] { return battle()->battleGetSpellCost(SpellID(SpellID::decode(spell)).toSpell(), hero); };
	}

	auto rounds(const char * spell, const CStack * target)
	{
		return [this, spell, target]
		{
			spells::BattleCast parameters(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::decode(spell)).toSpell());
			return parameters.mechanicsForTarget({spells::Destination(target)})->getEffectDuration();
		};
	}

	/// Health that a healing spell of the hero gives back, as its effect applies it.
	auto healed(const char * spell)
	{
		return [this, spell]
		{
			spells::BattleCast parameters(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::decode(spell)).toSpell());
			const auto mechanics = parameters.mechanicsForTarget({spells::Destination(swordsman)});
			return mechanics->applySpellBonus(mechanics->getRecipientEffectValue(swordsman), swordsman);
		};
	}

	/// Magic Resistance that a damaging spell of the hero meets, in points.
	auto resisted(const CGHeroInstance * caster, const CStack * target)
	{
		return [this, caster, target]
		{
			const auto hit = resistance::magicHitFor(*battle(), *SpellID(SpellID::FIREBALL).toSpell(), caster, spells::Mode::HERO, *target);
			return hit ? hit->usedBasisPoints / 100.0 : -1;
		};
	}

	/// Creatures, their Health together and the Health of each that a summoning spell brings. They leave again.
	std::tuple<int, int64_t, int64_t> summoned(const char * spell)
	{
		std::set<uint32_t> before;
		for(const auto * unit : battle()->battleGetAllUnits(true))
			before.insert(unit->unitId());
		castFreely(spell, attackerSideHero, spells::Destination(BattleHex(5 * GameConstants::BFIELD_WIDTH + 8)));
		for(const auto * unit : battle()->battleGetAllUnits(true))
			if(!before.contains(unit->unitId()))
			{
				const std::tuple result(unit->getCount(), unit->getAvailableHealth(), int64_t{unit->getMaxHealth()});
				battle()->removeUnit(unit->unitId());
				return result;
			}
		return {};
	}

	void loseHealth(const CStack * stack, int64_t lost)
	{
		auto state = stack->acquireState();
		state->damage(lost);
		battle()->updateUnit(stack->unitId(), state->save(), -lost);
	}

	void loseCreatures(const CStack * stack, int count) { loseHealth(stack, int64_t{count} * stack->getMaxHealth()); }

	void takesLess(const std::string & id, const CStack * victim, double melee, double ranged, double magic)
	{
		const auto * shooter = enemy("core:archer", 1);
		expectPercent(id, dealt(enemySwordsman, victim), -melee, "melee damage taken");
		expectPercent(id, dealt(shooter, victim, true), -ranged, "ranged damage taken");
		expectAdded(id, resisted(defenderSideHero, victim), magic, "Magic Resistance against a spell");
	}
};

class ChampionPassives : public ChampionPassiveTest, public testing::WithParamInterface<const char *>
{
public:
	using Check = std::function<void(ChampionPassives &, const std::string &)>;
	static const std::map<std::string, Check> & checks();
};

const std::map<std::string, ChampionPassives::Check> & ChampionPassives::checks()
{
	static const std::map<std::string, Check> result{
		{"paladin", [](auto & t, const auto & id)
		{
			const int health = t.swordsman->creatureId().toCreature()->getBaseHitPoints();
			ASSERT_GE(health, 7);
			t.expectAdded(id, [&] { return t.swordsman->getMaxHealth(); }, (health * 15 + 99) / 100, "15% Health, rounded up");
			ASSERT_EQ(t.skeleton->creatureId().toCreature()->getBaseHitPoints(), 6);
			t.expectAdded(id, [&] { return t.skeleton->getMaxHealth(); }, 1, "15% of 6 Health, rounded up");
			auto other = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACK_HEALTH, BonusSource::OTHER, 15, BonusSourceID());
			other->valType = BonusValueType::PERCENT_TO_BASE;
			t.skeleton->addNewBonus(other);
			t.expectAdded(id, [&] { return t.skeleton->getMaxHealth(); }, 1, "beside a share of another source");
			EXPECT_EQ(t.skeleton->getMaxHealth(), 7) << "the other share rounds down as before";
			t.expectAdded(id, [&] { return t.enemySwordsman->getMaxHealth(); }, 0, "Health of the enemy");
		}},
		{"hierophant", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.healed("core:cure"), 50, "Cure, rounded down", 2.5);
			t.expectPercent(id, t.healed("core:resurrection"), 50, "Resurrection");
		}},
		{"inquisitor", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.cost("core:meteorShower", t.defenderSideHero), 30, "Mana that the enemy pays", 5);
			t.expectAdded(id, t.cost("core:meteorShower", t.attackerSideHero), 0, "Mana that the hero pays");
			t.takesLess(id, t.swordsman, 0, 0, 10);
		}},
		{"bowmaster", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.dealt(t.archer, t.enemySwordsman, true), 25, "ranged damage");
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 0, "melee damage");
		}},
		{"wayfinder", [](auto & t, const auto & id)
		{
			t.expectPercent(id, [&] { return t.attackerSideHero->movementPointsLimit(); }, 15, "Movement", 1.5);
			t.expectAdded(id, [&] { return t.swordsman->getMovementRange(); }, 1, "Speed");
		}},
		{"warmonger", [](auto & t, const auto & id)
		{
			t.expectAdded(id, [&] { return t.swordsman->getMinDamage(false); }, 1, "minimum damage");
			t.expectAdded(id, [&] { return t.archer->getMaxDamage(true); }, 1, "maximum damage");
		}},
		{"fireLord", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.spellDealt("core:fireball", t.enemySwordsman), 30, "Fire");
			t.expectPercent(id, t.spellDealt("core:lightningBolt", t.enemySwordsman), 0, "Air");
		}},
		{"occultist", [](auto & t, const auto & id)
		{
			for(const char * spell : {"core:curse", "core:slow", "core:sorrow", "core:weakness"})
				t.expectAdded(id, t.rounds(spell, t.enemySwordsman), 2, spell);
			t.expectAdded(id, t.rounds("core:haste", t.swordsman), 0, "helpful spells");
		}},
		{"dreadlord", [](auto & t, const auto & id)
		{
			t.expectAdded(id, [&] { return t.enemySwordsman->moraleVal(); }, -4, "Morale of the enemy");
			t.expectAdded(id, [&] { return t.swordsman->moraleVal(); }, 0, "own Morale");
		}},
		{"revenant", [](auto & t, const auto & id)
		{
			t.takesLess(id, t.skeleton, 10, 10, 10);
			t.takesLess(id, t.swordsman, 0, 0, 0);
		}},
		{"deathweaver", [](auto & t, const auto & id)
		{
			const auto * warrior = t.own("core:skeletonWarrior", 3);
			const auto * zombie = t.own("core:walkingDead", 4);
			for(const auto * stack : {t.skeleton, warrior})
			{
				t.expectPercent(id, t.dealt(stack, t.enemySwordsman), 20, "Skeleton damage");
				t.expectAdded(id, [&] { return stack->getMaxHealth(); }, 2, "20% of 6 Health, rounded up");
			}
			t.expectPercent(id, t.dealt(zombie, t.enemySwordsman), 0, "damage of other undead");
			t.expectAdded(id, [&] { return zombie->getMaxHealth(); }, 0, "Health of other undead");
		}},
		{"conqueror", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 25, "melee damage");
			t.expectPercent(id, t.dealt(t.archer, t.enemySwordsman, true), 0, "ranged damage");
		}},
		{"taskmaster", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 10, "melee damage");
			t.expectPercent(id, t.dealt(t.archer, t.enemySwordsman, true), 10, "ranged damage");
			t.takesLess(id, t.swordsman, 10, 10, 10);
		}},
		{"sorcerer", [](auto & t, const auto & id)
		{
			for(const char * spell : {"core:fireball", "core:lightningBolt", "core:magicArrow", "core:implosion"})
				t.expectPercent(id, t.spellDealt(spell, t.enemySwordsman), 20, spell);
		}},
		{"spellbreaker", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.spellDealt("core:fireball", t.enemySwordsman), 5, "spell damage");
			auto * warded = t.enemy("core:swordsman", 2);
			warded->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::RESISTANCE, BonusSource::OTHER, 4000,
				BonusSourceID(), resistance::subtypeFor(resistance::Kind::MAGIC)));
			t.expectAdded(id, t.resisted(t.attackerSideHero, warded), -20, "Magic Resistance that the spell meets");
		}},
		{"khan", [](auto & t, const auto & id)
		{
			t.expectAdded(id, [&] { return t.swordsman->moraleVal(); }, 4, "Morale");
			t.expectAdded(id, [&] { return t.enemySwordsman->moraleVal(); }, 0, "Morale of the enemy");
		}},
		{"spiritwalker", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.cost("core:meteorShower", t.attackerSideHero), -30, "Mana", 5);
			t.expectAdded(id, t.cost("core:meteorShower", t.defenderSideHero), 0, "Mana of the enemy");
		}},
		{"ironhide", [](auto & t, const auto & id) { t.takesLess(id, t.swordsman, 10, 10, 0); }},
		{"riftwalker", [](auto & t, const auto & id)
		{
			t.beginCombat();
			const auto speed = [&] { return t.swordsman->getMovementRange(); };
			const auto initiative = [&] { return t.swordsman->getInitiative(); };
			t.expectAdded(id, speed, 2, "Speed in the first round");
			t.expectAdded(id, initiative, 2, "Initiative in the first round");
			t.expectAdded(id, [&] { return t.enemySwordsman->getMovementRange(); }, 0, "Speed of the enemy");
			t.endRound();
			t.expectAdded(id, speed, 0, "Speed in the second round");
			t.expectAdded(id, initiative, 0, "Initiative in the second round");
		}},
		{"elementalLord", [](auto & t, const auto & id)
		{
			// More Attack than the target's Defense shares one additive pool with the class, so the target has more Defense.
			auto * wall = t.enemy("core:swordsman", 2);
			wall->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::PRIMARY_SKILL, BonusSource::OTHER, 200,
				BonusSourceID(), BonusSubtypeID(PrimarySkill::DEFENSE)));
			for(const char * creature : {"core:airElemental", "core:stormElemental", "core:waterElemental", "core:iceElemental",
				"core:fireElemental", "core:energyElemental", "core:earthElemental", "core:magmaElemental", "core:psychicElemental", "core:magicElemental"})
			{
				auto * stack = t.own(creature, 3);
				t.expectPercent(id, t.dealt(stack, wall), 20, creature, 1);
				t.battle()->removeUnit(stack->unitId());
			}
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 0, "damage of other creatures");
		}},
		{"hellBaron", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 0, "damage to a full stack");
			t.loseCreatures(t.enemySwordsman, t.enemySwordsman->getCount() / 2);
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 0, "damage to half a stack");
			t.loseCreatures(t.enemySwordsman, 1);
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 25, "melee damage to a depleted stack");
			t.expectPercent(id, t.dealt(t.archer, t.enemySwordsman, true), 25, "ranged damage to a depleted stack");
			t.expectPercent(id, t.dealt(t.enemySwordsman, t.swordsman), 0, "damage of the enemy");
		}},
		{"artificer", [](auto & t, const auto & id)
		{
			const auto wear = [&](const char * item, ArtifactPosition slot) { t.giveArtifact(t.attackerSideHero, ArtifactID(ArtifactID::decode(item)), slot); };
			const auto given = [&](BonusType type)
			{
				const auto row = t.attackerSideHero->getFirstBonus(Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::CHAMPION_CLASS)));
				return row ? row->val : 0;
			};
			ASSERT_EQ(t.attackerSideHero->wornItemCount(), 0);
			t.choose(id);
			wear("core:centaurAxe", ArtifactPosition::BACKPACK_START);
			EXPECT_EQ(given(BonusType::GENERAL_DAMAGE_PREMY), 0) << "an item in the backpack";
			wear("core:angelicAlliance", ArtifactPosition::RIGHT_HAND);
			const int parts = ArtifactID(ArtifactID::decode("core:angelicAlliance")).toArtifact()->getConstituents().size();
			ASSERT_GT(parts, 1);
			EXPECT_EQ(given(BonusType::GENERAL_DAMAGE_PREMY), parts) << "a combined item";
			wear("core:quietEyeOfTheDragon", ArtifactPosition::RIGHT_RING);
			EXPECT_EQ(given(BonusType::GENERAL_DAMAGE_PREMY), parts + 1) << "and one more";
			EXPECT_EQ(given(BonusType::STACK_HEALTH), parts + 1);
			t.attackerSideHero->removeArtifact(ArtifactPosition::RIGHT_HAND);
			EXPECT_EQ(given(BonusType::GENERAL_DAMAGE_PREMY), 1) << "after taking the combined item off";
			t.expectAdded(id, [&] { return t.skeleton->getMaxHealth(); }, 1, "1% of 6 Health, rounded up");
			for(const auto & bonus : champions().at(id).definition.heroBonuses(40))
				EXPECT_EQ(bonus->val, 15) << "the most";
		}},
		{"summoner", [](auto & t, const auto & id)
		{
			t.beginCombat();
			for(const char * spell : {"new-horizons:summonTrolls", "new-horizons:summonLivingArmor", "new-horizons:elementalConvergence"})
			{
				const auto summoned = [&]
				{
					const auto [count, health, each] = t.summoned(spell);
					EXPECT_GT(count, 0) << spell;
					return std::tuple(count, health, each);
				};
				t.choose("");
				const auto [count, health, each] = summoned();
				t.choose(id);
				const auto [raisedCount, raisedHealth, raisedEach] = summoned();
				EXPECT_EQ(raisedCount, count) << spell;
				EXPECT_EQ(raisedEach, each + (each * 30 + 99) / 100) << spell;
				EXPECT_EQ(raisedHealth, health + count * (raisedEach - each)) << spell;
			}
		}},
		{"fenwalker", [](auto & t, const auto & id)
		{
			t.beginCombat();
			// Single creatures, so that a twentieth of the full Health of the stack fits into the wound.
			std::vector<const CStack *> all;
			for(int place = 0; place < 5; ++place)
			{
				all.push_back(t.addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode(place < 4 ? "core:azureDragon" : "core:boneDragon")),
					BattleHex((2 * place + 1) * GameConstants::BFIELD_WIDTH + 6), 1));
				t.loseHealth(all.back(), int64_t{all.back()->getMaxHealth()} * (20 + 10 * place) / 100);
			}
			const auto left = [&all]
			{
				std::vector<int64_t> result;
				for(const auto * stack : all)
					result.push_back(stack->getFirstHPleft());
				return result;
			};
			t.choose("");
			const auto before = left();
			t.endRound();
			EXPECT_EQ(left(), before) << "without the class";
			t.choose(id);
			t.endRound();
			const auto after = left();
			EXPECT_EQ(after[0], before[0]) << "the fourth in order";
			for(int healed : {1, 2, 3})
				EXPECT_EQ(after[healed] - before[healed], all[healed]->getMaxHealth() * 5 / 100) << healed;
			EXPECT_EQ(after[4], before[4]) << "undead";
		}},
		{"vizier", [](auto & t, const auto & id)
		{
			for(const char * creature : {"core:mage", "core:archMage", "core:masterGremlin"})
			{
				const CreatureID recruit(CreatureID::decode(creature));
				const auto price = recruit.toCreature()->getFullRecruitCost();
				const auto pays = [&](const CGHeroInstance * hero, EGameResID resource)
				{
					return newHorizonsEstates::quoteFor(price, 4, {}, hero, recruit).cost[resource];
				};
				const bool magi = creature != std::string("core:masterGremlin");
				t.expectPercent(id, [&] { return pays(t.attackerSideHero, EGameResID::GOLD); }, magi ? -50 : 0, creature);
				t.expectAdded(id, [&] { return pays(t.attackerSideHero, EGameResID::GEMS); }, 0, "other resources");
				t.expectAdded(id, [&] { return pays(t.defenderSideHero, EGameResID::GOLD); }, 0, "the price for the enemy");
			}
		}},
		{"archdruid", [](auto & t, const auto & id)
		{
			t.beginCombat();
			t.expectPercent(id, t.healed("core:resurrection"), 25, "a helpful spell");
			t.expectPercent(id, t.castDamage("core:lightningBolt", t.enemySwordsman), 0, "a harmful spell");
			const auto afterDispel = [&]
			{
				t.castFreely("core:bless", t.attackerSideHero, t.swordsman);
				EXPECT_TRUE(t.swordsman->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::BLESS))));
				t.castFreely("core:dispel", t.defenderSideHero, t.swordsman);
				return t.swordsman->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::BLESS)));
			};
			const auto [before, after] = t.compare(id, afterDispel);
			EXPECT_FALSE(before);
			EXPECT_TRUE(after);
		}},
		{"hexweaver", [](auto & t, const auto & id)
		{
			t.expectPercent(id, t.castDamage("core:lightningBolt", t.enemySwordsman), 20, "damage of a spell");
			t.expectPercent(id, t.healed("core:resurrection"), 0, "a helpful spell");
		}},
		{"gravecaller", [](auto & t, const auto & id)
		{
			t.beginCombat();
			t.setSpellPowerRating(t.attackerSideHero, 400);
			const auto * zombie = t.own("core:walkingDead", 3);
			const auto full = [&] { return int64_t{t.skeleton->unitBaseAmount()} * t.skeleton->getMaxHealth(); };
			t.loseCreatures(t.skeleton, t.skeleton->getCount() / 2);
			t.loseHealth(zombie, 1);
			t.loseHealth(t.swordsman, t.swordsman->getAvailableHealth() / 2);
			for(const char * chosen : {"", id.c_str()})
			{
				t.choose(chosen);
				const auto enemyBefore = t.enemySwordsman->getAvailableHealth();
				const auto before = t.skeleton->getAvailableHealth();
				const auto others = zombie->getAvailableHealth() + t.swordsman->getAvailableHealth();
				t.castFreely("core:lightningBolt", t.attackerSideHero, t.enemySwordsman);
				const auto dealt = enemyBefore - t.enemySwordsman->getAvailableHealth();
				ASSERT_GT(dealt, 100);
				EXPECT_EQ(t.skeleton->getAvailableHealth() - before, *chosen ? std::min(dealt * 15 / 100, full() - before) : 0) << chosen;
				EXPECT_EQ(zombie->getAvailableHealth() + t.swordsman->getAvailableHealth(), others);
			}
		}},
		{"archmage", [](auto & t, const auto & id)
		{
			t.beginCombat();
			t.expectPercent(id, t.castDamage("core:lightningBolt", t.enemySwordsman), 0, "the first spell");
			for(int casts = 1; casts <= 11; ++casts)
			{
				t.castFreely(casts % 2 ? "core:bless" : "core:haste", t.attackerSideHero, t.swordsman);
				t.expectPercent(id, t.castDamage("core:lightningBolt", t.enemySwordsman), std::min(50, 5 * casts), "after earlier spells");
			}
			t.expectPercent(id, t.healed("core:resurrection"), 50, "healing");
		}},
		{"scalelord", [](auto & t, const auto & id)
		{
			for(const int percent : {5, 10, 20, 50})
				t.expectAdded(id, [&] { return t.swordsman->favorableCreatureAbilityChanceBasisPoints(percent); }, 20 * percent, "an ability of a creature");
			t.expectAdded(id, [&] { return t.swordsman->favorableCreatureAbilityChanceBasisPoints(90); }, 1000, "no more than 100%");
			t.expectAdded(id, [&] { return t.enemySwordsman->favorableCreatureAbilityChanceBasisPoints(10); }, 0, "the enemy");
			const auto * mighty = t.own("core:mightyGorgon", 3);
			t.expectPercent(id, [&] { return deathStareChanceBasisPoints(*mighty, t.attackerSideHero, 10); }, 20, "Death Stare");
			const auto * ice = t.own("core:iceElemental", 4);
			t.expectAdded(id, [&] { return newHorizonsFrozen::chancePercent(t.battle()->getMagicRules(), *ice); },
				newHorizonsFrozen::chancePercent(t.battle()->getMagicRules()) * 20 / 100, "Freezing Touch");
		}},
		{"warlord", [](auto & t, const auto & id)
		{
			t.beginCombat();
			const BattleHex place = t.enemySwordsman->getPosition();
			auto * victim = t.addStack(BattleSide::DEFENDER, t.enemySwordsman->creatureId(), BattleHex(place.toInt() + 4 * GameConstants::BFIELD_WIDTH), 1000);
			const auto * fighter = t.addStack(BattleSide::ATTACKER, t.swordsman->creatureId(), BattleHex(victim->getPosition().toInt() - 1), t.swordsman->getCount());
			t.blockRetaliation(victim);
			t.choose("");
			const auto afterAttack = [&]
			{
				const int before = victim->getCount();
				EXPECT_TRUE(t.attack(fighter, victim->getPosition()));
				EXPECT_LT(victim->getCount(), before);
				// Against an equal stack that has killed nobody.
				return 100.0 * t.damage(fighter, t.enemySwordsman) / t.damage(t.swordsman, t.enemySwordsman);
			};
			// An attack changes the damage of any stack a little; that is the measure for the next ones.
			const double plain = afterAttack();
			EXPECT_FALSE(fighter->hasBonusOfType(BonusType::GENERAL_DAMAGE_PREMY)) << "without the class";
			t.choose(id);
			for(int kills = 1; kills <= 6; ++kills)
				EXPECT_NEAR(100 * afterAttack() / plain, 100 + std::min(25, 5 * kills), 0.6) << kills;
			EXPECT_FALSE(t.swordsman->hasBonusOfType(BonusType::GENERAL_DAMAGE_PREMY)) << "other stacks";
		}},
		{"warsinger", [](auto & t, const auto & id)
		{
			t.beginCombat();
			const auto spell = [&](const CGHeroInstance * hero, const CStack * target) { t.castFreely("core:haste", hero, target); };
			spell(t.defenderSideHero, t.enemySwordsman);
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 0, "before the hero casts");
			spell(t.attackerSideHero, t.archer);
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 15, "melee after the cast");
			t.expectPercent(id, t.dealt(t.archer, t.enemySwordsman, true), 15, "ranged after the cast");
			t.expectPercent(id, t.dealt(t.enemySwordsman, t.swordsman), 0, "the enemy");
			t.endRound();
			t.expectPercent(id, t.dealt(t.swordsman, t.enemySwordsman), 0, "the next round");
		}},
		{"primalist", [](auto & t, const auto & id)
		{
			t.beginCombat();
			const auto * other = t.enemy("core:swordsman", 3);
			for(const char * chosen : {"", id.c_str()})
			{
				t.choose(chosen);
				const double melee = t.damage(t.swordsman, t.enemySwordsman);
				const double ranged = t.damage(t.archer, t.enemySwordsman, true);
				const auto spared = t.damage(t.swordsman, other);
				for(int cast = 0; cast < 2; ++cast)
				{
					t.castFreely("core:magicArrow", t.attackerSideHero, t.enemySwordsman);
					EXPECT_NEAR(100 * t.damage(t.swordsman, t.enemySwordsman) / melee, *chosen ? 120 : 100, 0.6) << chosen << cast;
					EXPECT_NEAR(100 * t.damage(t.archer, t.enemySwordsman, true) / ranged, *chosen ? 120 : 100, 0.6) << chosen << cast;
				}
				EXPECT_EQ(t.damage(t.swordsman, other), spared) << "a stack that no spell hit";
				EXPECT_EQ(t.enemySwordsman->hasBonusOfType(BonusType::SPELL_WOUND), *chosen != 0);
				t.endRound();
				EXPECT_FALSE(t.enemySwordsman->hasBonusOfType(BonusType::SPELL_WOUND)) << "the next round";
			}
		}},
	};
	return result;
}

TEST_P(ChampionPassives, ChangesTheNumberItNames)
{
	const std::string id = std::string("new-horizons:") + GetParam();
	ASSERT_NO_FATAL_FAILURE(prepare(id));
	checks().at(GetParam())(*this, id);
}

INSTANTIATE_TEST_SUITE_P(All, ChampionPassives, testing::Values("paladin", "hierophant", "inquisitor", "bowmaster", "wayfinder",
	"warmonger", "fireLord", "occultist", "dreadlord", "revenant", "deathweaver", "conqueror", "taskmaster", "sorcerer", "spellbreaker",
	"khan", "spiritwalker", "ironhide", "riftwalker", "elementalLord", "hellBaron", "artificer", "summoner", "fenwalker",
	"vizier", "archdruid", "hexweaver", "gravecaller", "archmage", "scalelord", "warlord", "warsinger", "primalist"),
	[](const testing::TestParamInfo<const char *> & info) { return std::string(info.param); });

/// A passive is either on the list of the rules or has a check above, never both and never neither.
/// The rules name hero classes and texts of the original game.
class ChampionClassRulesTest : public vcmiTestData::OriginalDataTest
{
};

TEST_F(ChampionClassRulesTest, EveryPassiveIsCheckedOrListedAsNotImplemented)
{
	const auto known = champions();
	EXPECT_EQ(known.size(), 36u);
	for(const auto & [id, champion] : known)
	{
		const auto checked = ChampionPassives::checks().contains(id.substr(id.find(':') + 1));
		EXPECT_EQ(champion.definition.implemented, checked) << id;
		EXPECT_EQ(champion.level, 15) << id;
	}
}

/// Set NH_REQUIRE_CHAMPION_PASSIVES to see which passives are still missing.
TEST_F(ChampionClassRulesTest, NoPassiveIsMissingWhenAllAreRequired)
{
	if(!std::getenv("NH_REQUIRE_CHAMPION_PASSIVES"))
		GTEST_SKIP() << "Runs only with NH_REQUIRE_CHAMPION_PASSIVES";
	std::string missing;
	for(const auto & [id, champion] : champions())
		if(!champion.definition.implemented)
			missing += "\n" + id;
	EXPECT_TRUE(missing.empty()) << "Champion classes without their passive:" << missing;
}

TEST_F(ChampionClassRulesTest, TheTextsExistAndNameTheAmountsOfTheRules)
{
	const auto & texts = *LIBRARY->generaltexth;
	std::set<std::string> names;
	for(const auto & [id, champion] : champions())
	{
		const auto name = texts.translate(champion.definition.nameTextID);
		EXPECT_NE(name, champion.definition.nameTextID) << id;
		EXPECT_TRUE(names.insert(name).second) << name;
		const auto text = champion.definition.description().toString(&texts);
		EXPECT_NE(text, champion.definition.descriptionTextID) << id;
		// Every "%amount%" is filled in, so only the percent signs of the text itself remain.
		for(auto at = text.find('%'); at != std::string::npos; at = text.find('%', at + 1))
			EXPECT_TRUE(at > 0 && std::isdigit(static_cast<unsigned char>(text[at - 1]))) << id << ": " << text;
		const auto note = texts.translate("new-horizons.championClass.notImplemented");
		EXPECT_EQ(text.find(note) == std::string::npos, champion.definition.implemented) << id;
	}
}

TEST_F(ChampionClassRulesTest, InvalidRulesAreRefused)
{
	const auto valid = heroRules()["championClasses"];
	EXPECT_NO_THROW(validateChampionClasses(valid, true));
	const auto refused = [&valid](const std::function<void(JsonNode &)> & change)
	{
		auto rules = valid;
		change(rules);
		EXPECT_THROW(validateChampionClasses(rules, true), std::runtime_error);
	};
	refused([](JsonNode & rules) { rules["classes"].Struct().erase("core:knight"); });
	refused([](JsonNode & rules) { rules["classes"]["core:knight"].Vector().pop_back(); });
	refused([](JsonNode & rules) { rules["classes"]["core:knight"].Vector()[1] = rules["classes"]["core:knight"].Vector()[0]; });
	refused([](JsonNode & rules) { rules["level"].Integer() = 0; });
	refused([](JsonNode & rules) { rules["notImplemented"].Vector().emplace_back("new-horizons:paladin"); });
	refused([](JsonNode & rules) { rules["notImplemented"].Vector().emplace_back("new-horizons:nobody"); });
}
