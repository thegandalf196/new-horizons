/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "HeroCommandFixture.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/spells/ISpellMechanics.h"

#include <cstdlib>
#include <fstream>

/// Parity tool for the magical half of the Resistance rules. With
/// NH_SPELL_PARITY_TABLE set to a file path it writes, for every damaging
/// combat spell, the damage a hero's cast deals to each unit of a fixed
/// reference set at two Spell Power values: the raw amount and the amount
/// after CSpell::adjustRawDamage (vulnerabilities, protections and the cap).
/// Run it on the build before and on the build after a change and compare the
/// two files; identical files mean identical spell damage.
/// NH_SPELL_PARITY_RESISTANCE writes the same table from a battle whose
/// captured rules opt in to the Resistance rules.
/// The defending hero's skills are not a dimension yet; add them here when
/// the spell seam starts to read them.
/// Without the variable the test is skipped, so it costs ordinary runs nothing.
class SpellDamageParityTable : public HeroCommandFixture
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		if(!std::getenv("NH_SPELL_PARITY_RESISTANCE"))
			return;
		JsonNode rules = LIBRARY->engineSettings()->getValue(EGameSettings::MAGIC_NEW_HORIZONS);
		resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}
};

TEST_F(SpellDamageParityTable, WritesEveryDamagingSpellAgainstTheReferenceSet)
{
	const char * path = std::getenv("NH_SPELL_PARITY_TABLE");
	if(!path)
		GTEST_SKIP() << "set NH_SPELL_PARITY_TABLE to a file path to write the table";

	static const std::array<const char *, 14> referenceNames{
		"core:pikeman", "core:stoneGolem", "core:ironGolem", "core:goldGolem", "core:diamondGolem", "core:dwarf", "core:battleDwarf",
		"core:crystalDragon", "core:blackDragon", "core:fireElemental", "core:waterElemental", "core:lich", "core:efreet", "core:unicorn"};

	std::ofstream out(path, std::ios::trunc);
	ASSERT_TRUE(out.good()) << path;
	startGame();
	startBattle();
	BattleUnitsChanged removal;
	removal.battleID = BattleID(0);
	for(const auto * unit : battle()->battleGetAllUnits(false))
		removal.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
	gameHandler->sendAndApply(removal);

	std::vector<std::pair<std::string, const CStack *>> targets;
	int row = 0;
	for(const char * name : referenceNames)
	{
		const CreatureID creature(CreatureID::decode(name));
		if(creature == CreatureID::NONE)
			continue;
		if(const auto * stack = addStack(BattleSide::DEFENDER, creature, BattleHex(12, row++ % GameConstants::BFIELD_HEIGHT), 100))
			targets.emplace_back(name, stack);
	}
	ASSERT_FALSE(targets.empty());
	beginCombat();

	int rows = 0;
	for(const int spellPower : {5, 20})
	{
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, spellPower, ChangeValueMode::ABSOLUTE);
		for(const auto & spell : LIBRARY->spellh->objects)
		{
			if(!spell || !spell->isCombat() || !spell->isDamage() || spell->isSpecial() || spell->isCreatureAbility())
				continue;
			for(const auto & [name, target] : targets)
			{
				out << "sp" << spellPower << '\t' << spell->identifier << '\t' << name << '\t';
				try
				{
					spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell.get());
					const auto raw = spell->calculateDamage(attackerSideHero);
					out << raw << '\t' << spell->adjustRawDamage(attackerSideHero, target, raw)
						<< '\t' << spell->battleMechanics(&cast)->adjustEffectValue(target);
				}
				catch(const std::exception & problem)
				{
					out << "refused: " << problem.what();
				}
				out << '\n';
				++rows;
			}
		}
	}
	EXPECT_GT(rows, 0);
}
