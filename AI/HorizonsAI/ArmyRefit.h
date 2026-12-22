/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <vector>

class CCallback;
class CGHeroInstance;
class CGTownInstance;

namespace horizons
{
/// One stack a hero takes in its own town, from the garrison or from the recruits, into an empty
/// slot or in place of a weaker stack that stays behind as garrison.
struct Refit
{
	SlotID slot;
	bool replaces = false;
	CreatureID creature;
	int count = 0;
	std::optional<SlotID> garrison; ///< the garrison stack it comes from; otherwise `row` is recruited
	int row = -1;
	double gain = 0; ///< strength the army gains, in creature AI value
};
/// The exchanges that make the hero's army strongest, best first. A hero with seven weak stacks can
/// recruit nothing, however much gold and stock wait, and under Capped Leadership a stack that
/// is full never grows: only a better creature in its slot does. The army gains no more than `room`.
DLL_LINKAGE std::vector<Refit> planRefits(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero, int reserve,
	double room = std::numeric_limits<double>::max());

/// The summed gain of `planRefits` without a reserve, kept while neither army, the stock nor the
/// treasury changed that day: every hero's plan asks for every town.
class RefitLedger
{
	struct Entry
	{
		std::vector<int64_t> key;
		double gain = 0;
	};
	std::map<std::pair<ObjectInstanceID,ObjectInstanceID>,Entry> entries;
public:
	double gain(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero);
};
/// Sends the next command of the best exchange for the hero visiting `town`.
bool refitVisitor(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts, int reserve,
	double room = std::numeric_limits<double>::max());
/// The hero visiting `town` leaves its strongest stack there that the garrison has a slot for. It keeps a creature
/// of its last one. `surplus` is what it carries too much.
bool stationTroops(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts, double surplus);

struct Upgrade
{
	SlotID slot;
	CreatureID creature;
	double gain = 0; ///< strength the stack gains beyond what its price would buy elsewhere
};
/// The stack of the hero visiting `town` that gains most from an upgrade there: one the hero may still lead
/// in full, paid from the gold above the reserve and worth it at `goldWorth`.
DLL_LINKAGE std::optional<Upgrade> planUpgrade(CCallback & cb, const CGTownInstance & town, int reserve);
bool upgradeVisitor(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts, int reserve);
}
