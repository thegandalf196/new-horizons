/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "HeroCommandFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"

/// A battle in which one item is worn. Both sides field the same creatures and only
/// the attacking hero wears an item, so a difference between the sides comes from that item.
class ReworkedArtifactFixture : public HeroCommandFixture
{
protected:
	static constexpr int row = 2 * GameConstants::BFIELD_WIDTH;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void startBattleWearing(const char * artifact, ArtifactPosition slot)
	{
		startGame();
		for(const auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE})
			attackerSideHero->setPrimarySkill(skill, 100, ChangeValueMode::ABSOLUTE);
		for(const auto skill : {PrimarySkill::SPELL_POWER, PrimarySkill::KNOWLEDGE})
			attackerSideHero->setPrimarySkill(skill, 100, ChangeValueMode::ABSOLUTE);
		attackBefore = attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK);
		defenseBefore = attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), slot);
		startBattle();
	}

	CStack * own(const char * creature, int place = 0)
	{
		return addStack(BattleSide::ATTACKER, creatureByName(creature), BattleHex(leftHex - 4 * GameConstants::BFIELD_WIDTH + place * row), 100);
	}

	CStack * enemy(const char * creature, int place = 0)
	{
		return addStack(BattleSide::DEFENDER, creatureByName(creature), BattleHex(rightHex + 1 - 4 * GameConstants::BFIELD_WIDTH + place * row), 100);
	}

	int64_t damage(const CStack * attacker, const CStack * defender, bool ranged = false) const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(attacker, defender, 0, ranged)).damage.max;
	}

	/// How much more, in percent, the first attack deals than the second.
	static double percentMore(int64_t first, int64_t second)
	{
		return 100.0 * static_cast<double>(first) / static_cast<double>(second) - 100;
	}

	/// Damage of 1000 points that a hero's spell deals to a stack.
	static int64_t spellDamage(const char * spell, const CGHeroInstance * hero, const CStack * target)
	{
		return SpellID(SpellID::decode(spell)).toSpell()->adjustRawDamage(hero, target, 1000);
	}

	int gainedAttack() const { return attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK) - attackBefore; }
	int gainedDefense() const { return attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE) - defenseBefore; }

	int attackBefore = 0;
	int defenseBefore = 0;
};
