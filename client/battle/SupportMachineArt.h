/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/Point.h"

#include <optional>
#include <string>

class Canvas;
class CBattleInfoCallback;
class CStack;
class Rect;
namespace battle { class Unit; }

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
/// Marker badge drawn at the machine's hex, like the amount box of a creature stack.
void drawMarkers(Canvas & canvas, const Rect & hexRect, const battle::Unit & unit);
}
