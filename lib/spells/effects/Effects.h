/*
 * Effects.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include "Effect.h"
#include "../../GameConstants.h"
#include "../../bonuses/Bonus.h"

namespace spells
{
namespace effects
{

class DLL_LINKAGE Effects
{
public:
	using EffectsToApply = std::vector<std::pair<const Effect *, Target>>;

	using EffectsMap = std::map<std::string, std::shared_ptr<Effect>>;
	using EffectData = std::array<EffectsMap, GameConstants::SPELL_SCHOOL_LEVELS>;

	EffectData data;

	virtual ~Effects() = default;

	bool applicable(Problem & problem, const Mechanics * m) const;
	bool applicable(Problem & problem, const Mechanics * m, const Target & aimPoint, const Target & spellTarget) const;

	void forEachEffect(const int level, const std::function<void(const Effect *, bool &)> & callback) const;
	/// Enumerate only effects enabled by the captured mechanics profile.
	void forEachActiveEffect(const Mechanics * mechanics, const std::function<void(const Effect *, bool &)> & callback) const;

	EffectsToApply prepare(const Mechanics * m, const Target & aimPoint, const Target & spellTarget) const;

	/// Builds the effects map for a single spell level from its JSON config.
	static EffectsMap loadJson(const JsonNode & effectMap, const std::string & spellScope, const std::string & spellIdentifier);
};

/// What a Curse effect leaves on a stack: its own bonus under the current Curse rules, or
/// the legacy timed effect it hands the cast to.
struct CurseForecast
{
	const Effect * legacy = nullptr;
	std::optional<Bonus> bonus;
};
/// Empty when `effect` is not Curse's.
DLL_LINKAGE std::optional<CurseForecast> curseForecast(const Effect & effect, const Mechanics * mechanics);


}
}
