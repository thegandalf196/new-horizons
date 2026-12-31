/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "UnitEffect.h"

namespace nativeEvents { struct Context; }
namespace spells::effects::native
{
class DLL_LINKAGE Damage : public UnitEffect
{
public:
	void apply(ServerCallback *, const Mechanics *, const Target &) const override;
	SpellEffectValue getHealthChange(const Mechanics *, const Target &) const override;
	ForecastImplementation forecastImplementation(const Mechanics *) const override { return ForecastImplementation::CANONICAL_DAMAGE; }
	/// Exact finite HP-damage recipe; excludes stochastic/counted/destructive variants.
	bool supportsFiniteForecast() const;
	int64_t damageForTarget(size_t index, const Mechanics *, const battle::Unit *) const;
protected:
	bool isReceptive(const Mechanics *, const battle::Unit *) const override;
	std::pair<int64_t, int64_t> collateral(const nativeEvents::Context &, const Mechanics *, const battle::Unit *, int64_t) const;
	/// An item of the hero lets the spell also hit one enemy next to the target.
	void arc(const nativeEvents::Context &, const Mechanics *, const battle::Unit * neighbour, int32_t percent) const;
	/// An item of the hero lets the spell strike its first target again when the next round begins.
	void echo(const nativeEvents::Context &, const Mechanics *, const battle::Unit & target, int64_t damage) const;
	void describe(const nativeEvents::Context &, const Mechanics *, const battle::Unit *, int64_t kills,
		int64_t damage, bool multiple, int64_t ordinaryKills, int64_t ordinaryDamage, int64_t executedKills) const;
};
}
