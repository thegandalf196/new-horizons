/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <stdexcept>

namespace spells
{
/// Cast-local die identity survives changes to the recipient's resistance.
/// Whole-percent legacy rolls keep their original draw and sample units.
struct ResistanceSample
{
	enum class Scale { Percent, BasisPoints };
	int value = 99;
	Scale scale = Scale::Percent;
	int maximum() const { return scale == Scale::BasisPoints ? 10000 : 100; }
	int basisPoints() const
	{
		if(value < 0 || value >= maximum())
			throw std::invalid_argument("Resistance sample is outside its die");
		return scale == Scale::BasisPoints ? value : value * 100;
	}
	bool resists(int probabilityBasisPoints) const
	{
		return basisPoints() < probabilityBasisPoints;
	}
};
}
