/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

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
