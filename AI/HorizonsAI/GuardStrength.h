/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/bonuses/BonusEnum.h"
#include <map>
#include <vector>

class CCreature;
class JsonNode;

namespace horizons
{
/// How strong a creature fights as a guard, as a multiple of its AI value. The value does not follow every
/// change of a creature's statistics and leaves out what an ability does to an attacker, so both have a
/// term of their own; a factor for one creature holds only what they leave unexplained. A creature too few fights
/// are known of gets a cautious factor instead.
class DLL_LINKAGE GuardStrength
{
public:
	explicit GuardStrength(const JsonNode & node);
	double of(const CCreature & creature) const;

private:
	double workedOut(const CCreature & creature) const;
	struct Ability
	{
		BonusType type;
		double factor = 1;
	};

	double scale = 1;
	double body = 0;  ///< exponent of the statistics
	double value = 0; ///< exponent of the AI value
	std::vector<Ability> abilities;
	std::map<CreatureID, double> remainder;
	double unfitted = 1; ///< takes the place of a remainder where no fights tell it
	std::vector<double> table; ///< by creature: asked for every guard a hero looks at, and the same all game
};
}
