/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "ReworkedArtifactFixture.h"
#include "../../OriginalDataRequirement.h"

#include "../../../client/windows/NewHorizonsCreatureAbilityHelp.h"
#include "../../../lib/CBonusTypeHandler.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/CreatureAbilityChance.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/RoundMending.h"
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

namespace championPassiveTest
{
using namespace newHorizonsHeroes;

inline JsonNode heroRules()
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
inline std::map<std::string, Champion> champions()
{
	std::map<std::string, Champion> result;
	const auto rules = heroRules();
	for(const auto & heroClass : LIBRARY->heroclassesh->objects)
		if(const auto pair = championClassRules(resolveHeroRules(rules, heroClass->getId())["championClasses"]))
			for(const auto & entry : pair->classes)
				result[entry.id] = {heroClass->getId(), pair->level, entry};
	return result;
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

	/// Leaves the record of a spell that the hero did not cast with its own action, as Divine Mandate does:
	/// see PassiveDivineActionBudgetTest for the cast itself.
	void spellComesByItself(SpellID spell)
	{
		battle()->getSide(BattleSide::ATTACKER).wisdomCombatState.recordCompletedCast(spell, battle()->getRound());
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
}
