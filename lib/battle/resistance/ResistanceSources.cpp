/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceSources.h"

#include "../../GameLibrary.h"
#include "../../combatScripts/IDamageCalculatorScript.h"
#include "../../texts/CGeneralTextHandler.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
constexpr auto RESISTANCE_ROLE_GIVES = SourceRole::RESISTANCE;
constexpr auto RESISTANCE_ROLE_PIERCES = SourceRole::PENETRATION;

// id, name, English label, role, melee, ranged, while Defending
constexpr std::array<PhysicalSourceRow, static_cast<size_t>(PhysicalSource::COUNT)> RESISTANCE_SOURCE_ROWS{{
	{PhysicalSource::ARMORER, "armorer", "Armorer", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::FORMATION_FIGHTING, "armorer.formationFighting", "Formation Fighting", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::PAVISE, "armorer.pavise", "Pavise", RESISTANCE_ROLE_GIVES, false, true, true},
	{PhysicalSource::BASTION, "armorer.bastion", "Bastion", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::BATTLECRAFT_DEFEND, "battlecraft.defend", "Battlecraft", RESISTANCE_ROLE_GIVES, true, true, true},
	{PhysicalSource::BULWARK, "bulwark", "Bulwark of the Mire", RESISTANCE_ROLE_GIVES, true, true, true},
	{PhysicalSource::MIREBORN, "bulwark.mireborn", "Mireborn", RESISTANCE_ROLE_GIVES, true, true, true},
	{PhysicalSource::SHARED_COVER, "bulwark.sharedCover", "Shared Cover", RESISTANCE_ROLE_GIVES, true, true, true},
	{PhysicalSource::HOLDOUT, "tazar.holdout", "Holdout", RESISTANCE_ROLE_GIVES, true, true, true},
	{PhysicalSource::IMMOVABLE, "bulwark.immovable", "Immovable", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::HOLD_THE_LINE, "order.holdTheLine", "Hold the Line!", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::RIPOSTE, "order.riposte", "Riposte", RESISTANCE_ROLE_GIVES, true, false, false},
	{PhysicalSource::PROTECT, "order.protect", "Protect", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::SHIELD_OF_FAITH, "divineMandate.shieldOfFaith", "Shield of Faith", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::CRISIS_COMMAND, "command.crisisCommand", "Crisis Command", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::STONEBOUND, "elementalRebirth.stonebound", "Stonebound", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::BEDROCK, "elementalRebirth.bedrock", "Bedrock", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::HEAVENLY_GALE, "spell.heavenlyGale", "Heavenly Gale", RESISTANCE_ROLE_GIVES, false, true, false},
	{PhysicalSource::UNYIELDING_BONES, "xsi.unyieldingBones", "Unyielding Bones", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::USE_THE_GROUND, "mephala.useTheGround", "Use the Ground", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::GRAVEPLATE, "necromancy.graveplate", "Graveplate", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::STONE_SENTINEL, "piquedram.stoneSentinel", "Stone Sentinel", RESISTANCE_ROLE_GIVES, false, true, true},
	{PhysicalSource::IRON_HIDE, "alkin.ironHide", "Iron Hide", RESISTANCE_ROLE_GIVES, true, false, false},
	{PhysicalSource::ARCANE_BULWARK, "warcasting.arcaneBulwark", "Arcane Bulwark", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::COVERING_FIRE, "sylvan.coveringFire", "Covering Fire", RESISTANCE_ROLE_GIVES, false, true, false},
	{PhysicalSource::DAPPLED_COVER, "sylvan.dappledCover", "Dappled Cover", RESISTANCE_ROLE_GIVES, false, true, false},
	{PhysicalSource::LUCKY_RECOVERY, "sylvanLuck.luckyRecovery", "Lucky Recovery", RESISTANCE_ROLE_GIVES, false, true, false},
	{PhysicalSource::PHANTOM_FORM, "state.phantomForm", "Phantom Form", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::HARDENED, "academy.hardened", "Hardened", RESISTANCE_ROLE_GIVES, true, true, false},
	{PhysicalSource::BREAKTHROUGH, "battlecraft.breakthrough", "Breakthrough", RESISTANCE_ROLE_PIERCES, true, false, true},
	{PhysicalSource::ARCANE_SUPREMACY, "warcasting.arcaneSupremacy", "Arcane Supremacy", RESISTANCE_ROLE_PIERCES, true, true, false},
	{PhysicalSource::FEATHERED_FEINT, "lorelei.featheredFeint", "Feathered Feint", RESISTANCE_ROLE_PIERCES, true, true, false},
}};

constexpr int64_t resistanceSourcePercent(int64_t percent)
{
	return percent * 100;
}

/// Every final value of the table in one place: the number the older payload
/// carries, then what the Resistance rules make of it.
template<typename Emit>
void resistanceVisitSources(const DamageAttackInfo & attack, Kind kind, SourceRole role, Emit && emit)
{
	using enum PhysicalSource;
	const auto & facts = attack.resistanceFacts;
	const bool defending = countsAsDefending(attack);
	const auto give = [&](PhysicalSource source, int64_t basisPoints)
	{
		const auto & entry = row(source);
		if(basisPoints <= 0 || entry.role != role || (kind == Kind::MELEE ? !entry.melee : !entry.ranged)
			|| (entry.whileDefending && !defending))
			return;
		emit(source, static_cast<int32_t>(std::min<int64_t>(basisPoints, EFFECTIVE_CAP_BASIS_POINTS)));
	};
	const auto upTo = [](int64_t ceiling, int64_t value) { return std::min(ceiling, value); };

	// 5 / 10 / 15 by rank; the Armorer specialty raises the rank value and may reach 20.
	give(ARMORER, upTo(facts.armorerSpecialist ? 2000 : 1500, resistanceSourcePercent(attack.newHorizonsArmorerReductionPercent)));
	give(FORMATION_FIGHTING, attack.formationFightingReductionPercent > 0 ? 500 : 0);
	give(PAVISE, attack.paviseDamageReductionPercent > 0 ? 1500 : 0);
	give(BASTION, attack.armorerBastionFinalDamageMultiplier < 100 ? 1500 : 0);
	// The rank value with Entrench; Battlefield Mastery gives Defense instead of doubling it.
	give(BATTLECRAFT_DEFEND, attack.battlecraftDefendReductionPercent > 0
		? upTo(2000, resistanceSourcePercent(facts.battlecraftDefendPercent)) : 0);
	give(BULWARK, facts.bulwarkBasisPoints);
	give(MIREBORN, facts.mirebornBasisPoints);
	give(SHARED_COVER, facts.sharedCoverBasisPoints);
	give(HOLDOUT, facts.holdoutBasisPoints);
	give(IMMOVABLE, attack.bulwarkImmovableFinalDamageMultiplier < 100 ? 1000 : 0);
	give(HOLD_THE_LINE, upTo(facts.shieldMaster ? 2000 : 1500, resistanceSourcePercent(facts.holdTheLinePercent)));
	give(RIPOSTE, upTo(1000, resistanceSourcePercent(facts.ripostePercent)));
	give(PROTECT, upTo(1500, resistanceSourcePercent(facts.protectPercent)));
	give(SHIELD_OF_FAITH, upTo(1000, resistanceSourcePercent(facts.shieldOfFaithPercent)));
	give(CRISIS_COMMAND, attack.commandBeneficiaryDamageMultiplierPercent < 100 ? 1000 : 0);
	give(STONEBOUND, upTo(1000, attack.stoneboundPhysicalReductionBasisPoints));
	give(BEDROCK, upTo(1000, resistanceSourcePercent(facts.bedrockPercent)));
	give(HEAVENLY_GALE, heavenlyGaleBasisPoints(attack.heavenlyGaleDamageReductionBasisPoints));
	give(UNYIELDING_BONES, upTo(1500, attack.unyieldingBonesReductionBasisPoints));
	give(USE_THE_GROUND, upTo(1500, attack.useTheGroundReductionBasisPoints));
	give(GRAVEPLATE, upTo(2000, resistanceSourcePercent(facts.graveplatePercent)));
	give(STONE_SENTINEL, facts.stoneSentinelPercent > 0 ? levelGrownBasisPoints(500, facts.defenderHeroLevel, 1500) : 0);
	give(IRON_HIDE, upTo(1500, resistanceSourcePercent(attack.ironHideReductionPercent)));
	give(ARCANE_BULWARK, upTo(1000, resistanceSourcePercent(attack.arcaneBulwarkReductionPercent)));
	give(COVERING_FIRE, facts.coveringFireBasisPoints);
	give(DAPPLED_COVER, facts.dappledCoverBasisPoints);
	give(LUCKY_RECOVERY, facts.luckyRecoveryBasisPoints);
	give(PHANTOM_FORM, facts.phantomForm ? EFFECTIVE_CAP_BASIS_POINTS : 0);
	// 5 per hit taken, in total 10 rising to 20 with the hero's level; the marker carries thousandths.
	give(HARDENED, upTo(2000, int64_t{facts.hardenedPermille} * 10));

	give(BREAKTHROUGH, attack.defensiveStanceDamageReductionIgnorePercent > 0 ? 1500 : 0);
	give(ARCANE_SUPREMACY, attack.legacyPhysicalDamageReductionIgnorePercent > 0 ? 1000 : 0);
	// A mark that let the next attack ignore X% of the protection takes X / 2 points.
	give(FEATHERED_FEINT, upTo(1500, int64_t{attack.coordinatedPhysicalProtectionIgnorePercent} * 50));
}
}

const PhysicalSourceRow & row(PhysicalSource source)
{
	return RESISTANCE_SOURCE_ROWS.at(static_cast<size_t>(source));
}

bool countsAsDefending(const DamageAttackInfo & attack)
{
	return attack.resistanceFacts.defenderDefending;
}

void visitPayloadSources(const DamageAttackInfo & attack, Kind kind, SourceRole role, const PhysicalSourceVisitor & visitor)
{
	resistanceVisitSources(attack, kind, role, visitor);
}

int64_t payloadBasisPoints(const DamageAttackInfo & attack, Kind kind, SourceRole role)
{
	int64_t result = 0;
	resistanceVisitSources(attack, kind, role, [&result](PhysicalSource, int32_t basisPoints) { result += basisPoints; });
	return result;
}

BonusSourceID sourceIdOf(PhysicalSource source)
{
	// 'R' << 8: a block of custom source numbers that nothing else uses.
	return BonusSourceID(BonusCustomSource(0x5200 + static_cast<int32_t>(source)));
}

std::string payloadSourceLabel(PhysicalSource source)
{
	const auto & entry = row(source);
	const std::string textId = "newHorizons.resistance.source." + std::string(entry.name);
	if(LIBRARY && LIBRARY->generaltexth && LIBRARY->generaltexth->identifierExists(TextIdentifier(textId)))
		return LIBRARY->generaltexth->translate(textId);
	return std::string(entry.label);
}

int weakenedRetaliationBasisPoints(const DamageAttackInfo & attack)
{
	const auto & facts = attack.resistanceFacts;
	const int strongest = std::max({std::min(facts.feintPercent * 100, 5000), std::min(facts.evasiveFlightPercent * 100, 3000),
		facts.startled ? 5000 : 0, std::min<int>(facts.dauntlessBasisPoints, 5000)});
	return std::clamp(strongest, 0, 5000);
}

int32_t levelGrownBasisPoints(int32_t baseBasisPoints, int heroLevel, int32_t ceilingBasisPoints)
{
	return std::min(ceilingBasisPoints, baseBasisPoints + 100 * (std::max(0, heroLevel) / 2));
}

int32_t heavenlyGaleBasisPoints(int32_t olderBasisPoints)
{
	if(olderBasisPoints <= 0)
		return 0;
	// older = 5000 + 15 x Spell Power, final = 2500 + 10 x Spell Power.
	const int64_t spellPower = std::max<int64_t>(0, (int64_t{olderBasisPoints} - 5000) / 15);
	return static_cast<int32_t>(std::min<int64_t>(3500, 2500 + 10 * spellPower));
}
}

VCMI_LIB_NAMESPACE_END
