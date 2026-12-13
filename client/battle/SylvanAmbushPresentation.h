/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <boost/algorithm/string/replace.hpp>
#include <functional>
#include <string>

namespace sylvanAmbushPresentation
{
using Translate = std::function<std::string(const std::string &)>;

/// The shared battle query supplies the remaining rounds and policy eligibility.
inline std::string huntingPackTooltip(int roundsRemaining, const Translate & translate)
{
	if(roundsRemaining <= 0)
		return {};
	const auto duration = translate(roundsRemaining == 1
		? "new-horizons.combat.sylvanAmbush.huntingPack.currentRound"
		: "new-horizons.combat.sylvanAmbush.huntingPack.nextRound");
	auto help = translate("new-horizons.combat.sylvanAmbush.huntingPack.help");
	boost::replace_all(help, "%DURATION%", duration);
	return translate("new-horizons.combat.sylvanAmbush.huntingPack.title") + "\n\n" + help;
}
}
