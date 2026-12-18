/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../CUnitState.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
/// One of the two units as a walk plays it. It starts as an ordinary copy of the live
/// unit; once a blow ends or adds an effect, the copy keeps bonuses of its own, so the
/// blows after it are struck as the server strikes them. The battle is never changed.
class WalkedUnit
{
public:
	/// `endable`: whether the live unit holds an effect a blow can end (holdsEndable).
	WalkedUnit(const Unit & live, bool endable);
	static bool holdsEndable(const Unit & unit);
	~WalkedUnit();
	WalkedUnit(const WalkedUnit &) = delete;
	WalkedUnit & operator=(const WalkedUnit &) = delete;

	CUnitState & state() { return projected ? *projected : *plain; }
	const CUnitState & state() const { return projected ? *projected : *plain; }
	/// Ends the effects `selector` picks, as the server removes them; effects added later stay.
	/// Only a unit that held an effect that a blow ends, or that a blow changed, is searched.
	void end(const CSelector & selector);
	/// Removes the effects `selector` picks, as a spell that refreshes its own effects does.
	void remove(const CSelector & selector);
	/// Gives the unit an effect, as a landed spell or ability does. With `refresh`, an effect
	/// the unit already holds (the same identity) stays as it is, as a repeated spell leaves it.
	void add(const Bonus & bonus, bool refresh = false);
	/// A blow has ended or added an effect of this unit.
	bool changed() const { return projected != nullptr; }

private:
	class Bonuses;
	void project();

	const Unit & live;
	/// The ordinary copy; once projected, the source the unit's own bonuses are read from.
	std::shared_ptr<CUnitState> plain;
	/// The live unit carries an effect a blow can end; checked once, a walk runs often.
	bool endable = false;
	std::unique_ptr<Bonuses> bonuses;
	std::unique_ptr<CUnitStateDetached> projected;
};
}

VCMI_LIB_NAMESPACE_END
