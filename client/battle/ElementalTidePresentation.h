/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/NewHorizonsElementalTides.h"
#include "../../lib/Color.h"
#include "TideOrbTimeline.h"

class IImage;
class CBattleInfoCallback;
namespace battle
{
class Unit;
}

/// Data-driven presentation of Elemental Tides: names, art stems with stock
/// fallbacks and colours come from config/widgets/elementalTides.json.
namespace elementalTidePresentation
{
using Tide = newHorizonsElementalTides::Tide;

struct Style
{
	std::string name;
	std::string orb;
	std::string swirl;
	std::string badge;
	std::string fallbackAnimation;
	int fallbackFrame = 0;
	ColorRGBA color;
};

const Style & style(Tide tide);
int orbSize();
int badgeSize();

/// The authored orb when packed, otherwise the stock school icon; 'authored' reports which.
std::shared_ptr<IImage> loadOrb(Tide tide, bool & authored);
/// Frame counts and timings of the orb's pre-rendered swirl sheets.
const TideOrbTimeline::Layout & swirlLayout();
/// The orb's swirl sheet (row 0: idle loop, row 1: scale-in, orbSize() square frames),
/// or null while it is not packed or does not have the configured layout.
std::shared_ptr<IImage> loadOrbSwirl(Tide tide);
/// The authored 16 px badge when packed, otherwise the stock icon scaled down.
std::shared_ptr<IImage> loadBadge(Tide tide);
/// The stock 32 px school icon for the creature window's status slot.
std::shared_ptr<IImage> loadStatusIcon(Tide tide);

/// Status bar line, e.g. "Air Tide — next: Water".
std::string statusLine(Tide tide);
/// What the tide gives its Elementals at a Skill rank (1..3).
std::string effectText(Tide tide, int rank);
/// Right-click popup: the current tide at each present hero's rank and the next tide.
std::string popupText(const CBattleInfoCallback & battle, Tide tide);

/// What one stack currently gets from the tides, read from its live bonuses.
struct UnitReadout
{
	std::optional<Tide> tide;
	int strength = 0;
	std::vector<std::string> effects;
	int slowPercent = 0;
	int emberWakePercent = 0;
	bool shown() const { return tide.has_value() || slowPercent > 0 || emberWakePercent > 0; }
	/// Icon tide: the ridden tide, or Water/Fire for a tide debuff.
	Tide iconTide() const;
	bool operator==(const UnitReadout &) const = default;
};
UnitReadout forUnit(const battle::Unit & unit);
std::string tooltip(const UnitReadout & readout);
}
