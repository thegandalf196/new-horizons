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
	if(manufacture == FactionID::TOWER)
		return Kind::ARCANE_WARD;
	if(manufacture == FactionID::FORTRESS)
		return Kind::WITCH_HUT;
	if(manufacture == FactionID::STRONGHOLD)
		return Kind::SHAMAN_TONIC;
	if(manufacture.getNum() >= 0 && manufacture.getNum() < 9)
		return Kind::SINGLE_TARGET_TREATMENT;
	return Kind::PLAIN_TREATMENT;
}

bool restoresHealth(Kind kind)
{
	return kind != Kind::ARCANE_WARD && kind != Kind::SHAMAN_TONIC;
}

int64_t hospitallerTreatment(int supply)
{
	return 60 + 2 * int64_t{nonNegative(supply)};
}

int32_t arcaneWardMana(int supply)
{
	return 1 + nonNegative(supply) / 20;
}

int64_t witchHutTreatment(int supply)
{
	return 30 + int64_t{nonNegative(supply)};
}

int32_t witchHutSpellPower(int supply)
{
	return nonNegative(supply);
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
