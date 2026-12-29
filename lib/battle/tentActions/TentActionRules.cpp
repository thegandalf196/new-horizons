/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentActionRules.h"
#include <limits>
#include <stdexcept>

namespace tentActions
{
namespace
{
int nonNegative(int supply)
{
	if(supply < 0)
		throw std::invalid_argument("Negative Supply for a Tent action");
	return supply;
}
}

Kind kindOf(FactionID manufacture)
{
	if(manufacture == FactionID::CASTLE)
		return Kind::HOSPITALLER;
	if(manufacture == FactionID::RAMPART)
		return Kind::GROVE_SANCTUARY;
	if(manufacture == FactionID::TOWER)
		return Kind::ARCANE_WARD;
	if(manufacture == FactionID::INFERNO)
		return Kind::PAIN_ALTAR;
	if(manufacture == FactionID::NECROPOLIS)
		return Kind::EMBALMERS_PAVILION;
	if(manufacture == FactionID::DUNGEON)
		return Kind::SHADOW_APOTHECARY;
	if(manufacture == FactionID::STRONGHOLD)
		return Kind::SHAMAN_TONIC;
	if(manufacture == FactionID::FORTRESS)
		return Kind::WITCH_HUT;
	if(manufacture == FactionID::CONFLUX)
		return Kind::ELEMENTAL_SANCTUARY;
	return Kind::PLAIN_TREATMENT;
}

bool restoresHealth(Kind kind)
{
	return kind != Kind::ARCANE_WARD && kind != Kind::SHAMAN_TONIC;
}

bool isMultiTargetKind(Kind kind)
{
	return kind == Kind::GROVE_SANCTUARY || kind == Kind::PAIN_ALTAR
		|| kind == Kind::EMBALMERS_PAVILION || kind == Kind::SHADOW_APOTHECARY
		|| kind == Kind::ELEMENTAL_SANCTUARY;
}

bool isAreaKind(Kind kind)
{
	return kind == Kind::GROVE_SANCTUARY || kind == Kind::EMBALMERS_PAVILION;
}

bool isTwoStepKind(Kind kind)
{
	return kind == Kind::PAIN_ALTAR || kind == Kind::SHADOW_APOTHECARY;
}

uint8_t opposingElementalFamily(uint8_t familyMask)
{
	uint8_t result = 0;
	if(familyMask & 1u) // Air -> Earth
		result |= 8u;
	if(familyMask & 8u) // Earth -> Air
		result |= 1u;
	if(familyMask & 2u) // Fire -> Water
		result |= 4u;
	if(familyMask & 4u) // Water -> Fire
		result |= 2u;
	return result;
}

int64_t hospitallerTreatment(int supply)
{
	return 60 + 2 * int64_t{nonNegative(supply)};
}

int64_t grovePerStack(int supply)
{
	return 25 + 9 * int64_t{nonNegative(supply)} / 10;
}

int64_t grovePool(int supply)
{
	return 75 + 5 * int64_t{nonNegative(supply)} / 2;
}

int32_t arcaneWardMana(int supply)
{
	return 1 + nonNegative(supply) / 40;
}

int64_t painAltarBudget(int supply)
{
	return 80 + 5 * int64_t{nonNegative(supply)} / 2;
}

int64_t painAltarSacrifice(int64_t restoredHP)
{
	if(restoredHP <= 0)
		return 0;
	if(restoredHP > (std::numeric_limits<int64_t>::max() - 2) / 2)
		return std::numeric_limits<int64_t>::max();
	return (2 * restoredHP + 2) / 3;
}

int64_t painAltarMaxAffordableRestore(int64_t maxSacrifice)
{
	if(maxSacrifice <= 0)
		return 0;
	if(maxSacrifice >= std::numeric_limits<int64_t>::max() / 3)
		return std::numeric_limits<int64_t>::max();
	return 3 * maxSacrifice / 2;
}

int64_t embalmerFumes(int supply)
{
	return 20 + 3 * int64_t{nonNegative(supply)} / 4;
}

int64_t shadowApothecaryTreatment(int supply)
{
	return 25 + 9 * int64_t{nonNegative(supply)} / 10;
}

int32_t shadowApothecaryRange(int supply)
{
	return 1 + nonNegative(supply) / 30;
}

int64_t witchHutTreatment(int supply)
{
	return 30 + int64_t{nonNegative(supply)};
}

int32_t witchHutSpellPower(int supply)
{
	return nonNegative(supply) / 20;
}

int32_t yurtTonicBasisPoints(int supply)
{
	const auto value = 3500 + 25 * int64_t{nonNegative(supply)};
	return static_cast<int32_t>(std::min<int64_t>(value, 100000));
}

int64_t yurtTonicCap(int supply)
{
	return 65 + 9 * int64_t{nonNegative(supply)} / 4;
}

int64_t elementalSanctuaryPrimary(int supply)
{
	return 40 + 3 * int64_t{nonNegative(supply)} / 2;
}

int64_t elementalSanctuarySecondary(int supply)
{
	return 30 + 5 * int64_t{nonNegative(supply)} / 4;
}

int64_t scalePercent(int64_t value, int64_t percent)
{
	if(value < 0 || percent < 0)
		throw std::invalid_argument("Negative Tent action scaling");
	return value / 100 * percent + value % 100 * percent / 100;
}

int64_t scaleBasisPoints(int64_t value, int64_t basisPoints)
{
	if(value < 0 || basisPoints < 0)
		throw std::invalid_argument("Negative Tent action scaling");
	const auto whole = value / 10000;
	if(basisPoints > 0 && whole > std::numeric_limits<int64_t>::max() / basisPoints)
		return std::numeric_limits<int64_t>::max();
	return whole * basisPoints + value % 10000 * basisPoints / 10000;
}
}
