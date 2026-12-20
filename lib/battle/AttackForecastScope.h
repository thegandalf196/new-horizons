/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

VCMI_LIB_NAMESPACE_BEGIN

/// While one lives on this thread, a player's view answers as the battle does about either side:
/// an attack forecast reads whatever changes what the attack deals or which blows it makes, the
/// enemy hero's perks and specialties and an enemy creature's triggered casts included. Only the
/// engagement's entry points open it; every other reader keeps what its side may know.
class DLL_LINKAGE AttackForecastScope
{
public:
	AttackForecastScope();
	~AttackForecastScope();
	AttackForecastScope(const AttackForecastScope &) = delete;
	AttackForecastScope & operator=(const AttackForecastScope &) = delete;
	static bool active();
};

VCMI_LIB_NAMESPACE_END
