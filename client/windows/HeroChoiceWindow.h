/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

/// "Confirm" (IOKAY) and "later" (ICANCEL) are centred as a pair, with the button width and
/// the distance of the stock message box (CMessage::drawIWindow).
namespace heroChoiceButtons
{
constexpr int WIDTH = 64;
constexpr int DISTANCE = 18;

constexpr int confirmX(int windowWidth)
{
	return (windowWidth - DISTANCE) / 2 - WIDTH;
}

constexpr int laterX(int windowWidth)
{
	return (windowWidth + DISTANCE) / 2;
}
}

/// A window that asks for a hero's open choice. The choice belongs to the hero, so it
/// stays there when the window goes away without an answer.
class IHeroChoiceWindow
{
public:
	virtual ~IHeroChoiceWindow() = default;

	virtual QueryID choiceID() const = 0;
	/// Closes the topmost window whether or not the choice has been made.
	virtual void withdraw() = 0;
};
