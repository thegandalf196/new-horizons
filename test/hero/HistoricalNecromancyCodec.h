/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../server/battles/HistoricalNecromancy087Fixture.h"
#include "../../lib/entities/hero/NewHorizonsNecromancyPolicy.h"

namespace necromancyCodecTest
{
enum class Epoch { ABSENT, V1, V2 };

// Rebuild the 31-skill captures in config/newHorizonsPerks.json at a08ffecbae,
// 51d6dc8eb8 and 1d2c3ef8be. Only Necromancy differs between those revisions.
inline JsonNode published(Epoch epoch)
{
	JsonNode rules(JsonPath::builtin("test/newHorizonsHistoricalHeroLuckPerks"));
	rules.setOverrideFlag(true);
	const auto first = necromancy087Test::rules();
	rules["sourceDocument"] = first["sourceDocument"];
	rules["sourceSha256"].String() = "05a5c09cdd4549af9749b73ba8144a182cdb6317171b6d1829c576c6325b6866";
	rules["offerWeightPolicyVersion"].Integer() = 2;
	rules["perkProgressionPolicyVersion"].Integer() = 1;
	rules["perkOfferNormalization"]["maximumPreferenceRatio"].Float() = 2.0;
	rules["perkOfferNormalization"]["mathVersion"].Integer() = 1;

	// The saved descriptions, identities and order are part of the capture.
	const auto setPerk = [&](const char * skill, size_t slot, const char * id, const char * name, const char * description)
	{
		auto & row = rules["skills"][skill]["perks"].Vector().at(slot);
		row["id"].String() = id;
		row["name"].String() = name;
		row["description"].String() = description;
		row["effect"]["description"].String() = description;
	};
	setPerk("new-horizons:offense", 1, "new-horizons:offense.encirclement", "Spearhead",
		"Charge! grants an additional +5 percentage points of damage.");
	setPerk("new-horizons:armorer", 0, "new-horizons:armorer.shieldMaster", "Shield Master",
		"Hold the Line! grants an additional +5 percentage points of physical damage reduction.");
	setPerk("new-horizons:command", 5, "new-horizons:command.combinedArms", "Combined Arms",
		"Focus Fire! grants friendly melee attacks 50% of its damage bonus against the designated target. "
		"Feint! grants an additional +5 percentage points of retaliation damage reduction, up to its final "
		"60% cap.");
	setPerk("new-horizons:lightMagic", 9, "new-horizons:lightMagic.crusader", "Exalted Champion",
		"The Chosen lasts 1 additional round, added after its nominal duration cap.");
	setPerk("new-horizons:spellcraft", 0, "new-horizons:spellcraft.crossSchoolFormula", "Cross-School Formula",
		"After your hero casts a combat spell, their next combat spell this round or next gains +10% to the "
		"part of its effect determined by Spell Power. Both spells must belong to at least one magic school "
		"and have no school in common. The comparison always uses your hero's last combat spell, even if it "
		"was countered or resisted.");
	if(epoch == Epoch::ABSENT)
		return rules;

	rules["skills"]["new-horizons:necromancy"] = first["skills"]["new-horizons:necromancy"];
	rules[newHorizonsNecromancy::POLICY_KEY] = first[newHorizonsNecromancy::POLICY_KEY];
	if(epoch == Epoch::V1)
		return rules;

	static constexpr char policy[] = R"NH_POLICY({
		"version": 2,
		"skeletonLeadershipReductionPercent": [0, 50, 60, 70],
		"lordOfTheDeadLeadershipReductionPercent": 90,
		"deathMarchSpeed": 2,
		"bonewardMagicalReductionPercent": 0,
		"tombGuardAdditionalRetaliations": 0,
		"graveplatePhysicalReductionPercent": 20,
		"graveKnowledgeRecoveryPercent": 50,
		"bonewardMagicResistancePercent": 50,
		"tombGuardDoubleStrike": true,
		"deadMansLuckBonus": 3,
		"boneCollectorRaiseBonusPercent": 50,
		"soulHarvesterManaPerRaisedCreature": 1,
		"soulHarvesterManaCap": 50
	})NH_POLICY";
	rules[newHorizonsNecromancy::POLICY_KEY] = JsonNode(policy, sizeof(policy) - 1, "HistoricalNecromancyV2");
	setPerk("new-horizons:necromancy", 0, "new-horizons:necromancy.graveKnowledge", "Grave Knowledge",
		"After victory, restore 50% of this hero's own eligible fallen Skeletons and Skeleton Warriors in "
		"their original forms, rounded down separately for each form. Destroyed remains, summoned creatures "
		"and clones are excluded. This recovery does not count as newly raised creatures for Soul Harvester.");
	setPerk("new-horizons:necromancy", 1, "new-horizons:necromancy.darkConversion", "Boneward",
		"Skeletons and Skeleton Warriors commanded by this hero gain 50% Magic Resistance against eligible "
		"hostile spells. This is a chance to resist the spell, not damage reduction.");
	setPerk("new-horizons:necromancy", 2, "new-horizons:necromancy.blackHarvest", "Soul Harvester",
		"After victory, recover 1 Mana for each new Skeleton or Skeleton Warrior raised by Necromancy, up to "
		"50 Mana per battle. Zombies and Grave Knowledge recovery do not count.");
	setPerk("new-horizons:necromancy", 3, "new-horizons:necromancy.corpsePreservation", "Death March",
		"Skeletons and Skeleton Warriors commanded by this hero gain +2 Speed. Initiative is unchanged.");
	setPerk("new-horizons:necromancy", 4, "new-horizons:necromancy.masterOfBones", "Bone and Steel",
		"Skeletons raised by Necromancy are raised as their upgraded form when the appropriate Necropolis "
		"upgrade is available to the player.");
	setPerk("new-horizons:necromancy", 5, "new-horizons:necromancy.boneCollector", "Bone Collector",
		"Necromancy raises 50% more new Skeletons and Skeleton Warriors, rounded down. Grave Knowledge "
		"recovery is unchanged.");
	setPerk("new-horizons:necromancy", 6, "new-horizons:necromancy.deathLord", "Graveplate",
		"Skeletons and Skeleton Warriors commanded by this hero take 20% less physical damage.");
	setPerk("new-horizons:necromancy", 7, "new-horizons:necromancy.ossuary", "Dead Man's Luck",
		"Skeletons and Skeleton Warriors commanded by this hero gain +3 Luck, subject to the normal Luck "
		"limit.");
	setPerk("new-horizons:necromancy", 8, "new-horizons:necromancy.soulHarvester", "Tomb Guard",
		"Skeletons and Skeleton Warriors commanded by this hero strike twice when making a normal melee "
		"attack. Retaliations are unchanged. Multiple Double Strike effects do not add more strikes.");
	return rules;
}

// Live owners need the finite Command marker to admit any non-Authority
// registry. Raw historical inputs must retain their original absence.
inline JsonNode admitted(Epoch epoch)
{
	auto rules = published(epoch);
	rules["commandPolicyVersion"].Integer() = 1;
	return rules;
}
}
