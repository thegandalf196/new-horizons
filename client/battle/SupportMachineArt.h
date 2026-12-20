/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/Rect.h"

#include <optional>
#include <string>

class Canvas;
class CBattleInfoCallback;
class CStack;
class BattleHex;
namespace battle { class Unit; }

/// Where a stack's amount box and a Cart or Tent's hit-marker badge sit, relative to a hex centre.
namespace battleCountLayout
{
/// Amount box inside the stack's own hex, used when its front hex is occupied.
constexpr Point INSIDE_OFFSET(-15, 1);
/// Amount box in the free front hex of a stack facing right, or facing left.
constexpr Point OUTSIDE_RIGHT_OFFSET(-22, 1);
constexpr Point OUTSIDE_LEFT_OFFSET(-8, -14);
constexpr Point MARKER_SIZE(30, 15);

/// The badge takes the inside amount-box slot of the machine's own hex. Other stacks only
/// draw their boxes in their own hexes or in free hexes, so no neighbouring amount box,
/// shield bar or Leadership badge can reach it.
inline Rect markerBadge(const Point & hexCenter)
{
	return Rect(hexCenter + INSIDE_OFFSET, MARKER_SIZE);
}
}

/// Battlefield presentation of the deployed Ammo Cart and First Aid Tent.
namespace supportMachineArt
{
struct FrameRegistration
{
	Point margins;
	Point canvas;
};

/// The equipped faction animation of a deployed Cart or Tent; empty for the stock machine.
AnimationPath variant(const CBattleInfoCallback & battle, const CStack & stack);
/// Where a variant's small frames sit inside the creature canvas, read from the
/// descriptor's margins, width and height; none when its frames fill the canvas.
std::optional<FrameRegistration> registration(const AnimationPath & variant);
/// "current/maximum" hit markers of a marker machine; empty for any other unit.
std::string markerText(const battle::Unit & unit);
/// Marker badge drawn inside the machine's own hex, where a stack's inside amount box goes.
void drawMarkers(Canvas & canvas, const Rect & hexRect, const battle::Unit & unit);
/// Render row of a stack's amount box: a marker machine's badge goes after every row,
/// so no creature standing below covers it.
BattleHex amountTile(const CStack & stack, const BattleHex & location);
}
