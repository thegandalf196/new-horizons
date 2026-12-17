/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

VCMI_LIB_NAMESPACE_BEGIN

/// While one lives on this thread, a player's view checks a creature's own triggered casts,
/// such as a spell after its attack, as the battle does: attack forecasts read them for either
/// side, as they read the creature's abilities. Everything else keeps what the view may know:
/// hero and active casts, and the older battle AI's own evaluations.
class DLL_LINKAGE PublicCreatureTriggers
{
public:
	PublicCreatureTriggers();
	~PublicCreatureTriggers();
	PublicCreatureTriggers(const PublicCreatureTriggers &) = delete;
	PublicCreatureTriggers & operator=(const PublicCreatureTriggers &) = delete;
	static bool active();
};

VCMI_LIB_NAMESPACE_END
