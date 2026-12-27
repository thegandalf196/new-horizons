/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"

#include "../../lib/CCreatureHandler.h"
#include "../../lib/constants/StringConstants.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/entities/artifact/CArtHandler.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"

namespace
{
using Casts = std::set<std::pair<std::string, std::string>>;

class NewHorizonsCreatureSpellsTest : public vcmiTestData::OriginalDataTest
{
protected:
	void SetUp() override
	{
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the separate New Horizons native profile";
	}

	const JsonNode rules{JsonPath::builtin("config/newHorizonsMagic")};

	/// The retired spells that these bonuses cast, as owner and spell.
	void collectRetired(const std::string & owner, const BonusList & bonuses, Casts & result) const
	{
		static const std::set<BonusType> castingTypes = {
			BonusType::SPELLCASTER, BonusType::ENCHANTER, BonusType::ADJACENT_SPELLCASTER, BonusType::SPELL_AFTER_ATTACK,
			BonusType::SPELL_BEFORE_ATTACK, BonusType::SPELL_LIKE_ATTACK, BonusType::OPENING_BATTLE_SPELL,
			BonusType::WEEKLY_OPENING_SPELL, BonusType::SPELL};
		for(const auto & bonus : bonuses)
		{
			if(!castingTypes.contains(bonus->type))
				continue;
			const auto id = bonus->subtype.as<SpellID>();
			const auto * spell = id.hasValue() ? id.toSpell() : nullptr;
			if(spell && spell->isCommonHeroSpell() && !newHorizonsMagic::spellIsCurrent(rules, id))
				result.emplace(owner, spell->getJsonKey());
		}
	}
};
}

// A new creature ability must name a spell of the current rules. The rows below are the known
// exceptions; remove a row when its creature changes.
TEST_F(NewHorizonsCreatureSpellsTest, NoOtherCreatureCastsARetiredSpell)
{
	const Casts known = {
		// Settled: the design names this spell for the creature.
		{"core:ogreMage", "core:bloodlust"},
		{"core:fireDragonFly", "core:weakness"},
		// Blinding is the creature's own ability; heroes only lost the spell.
		{"core:unicorn", "core:blind"},
		{"core:warUnicorn", "core:blind"},
		{"new-horizons:faerie", "core:blind"},
		// The design names no successor yet.
		{"core:stormElemental", "core:protectAir"},
		{"core:iceElemental", "core:protectWater"},
		{"core:energyElemental", "core:protectFire"},
		{"core:magmaElemental", "core:protectEarth"},
		{"core:enchanter", "core:haste"},
		{"core:enchanter", "core:stoneSkin"},
		{"core:enchanter", "core:weakness"},
		{"core:enchanter", "core:airShield"},
	};
	Casts found;
	for(const auto & creature : LIBRARY->creh->objects)
		if(creature)
			collectRetired(creature->getJsonKey(), creature->getExportedBonusList(), found);
	EXPECT_EQ(found, known);
}

TEST_F(NewHorizonsCreatureSpellsTest, NoOtherArtifactCastsARetiredSpell)
{
	// The hat's text says that this grant does not bypass the current spell list.
	const Casts known = {{"core:seaCaptainsHat", "core:scuttleBoat"}};
	Casts found;
	for(const auto & artifact : LIBRARY->arth->objects)
		if(artifact)
			collectRetired(artifact->getJsonKey(), artifact->getExportedBonusList(), found);
	EXPECT_EQ(found, known);
}
