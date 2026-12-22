/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../constants/EntityIdentifiers.h"
#include <map>

class CGameInterface;
class CGHeroInstance;

/// Whether the hero's player can answer its open choice now: it has a number and no answer waits already.
DLL_LINKAGE bool canAnswerHeroChoice(const CGHeroInstance & hero);
/// Asks an interface for the hero's open choice, through the call that belongs to its kind.
DLL_LINKAGE void presentHeroChoice(CGameInterface & receiver, const CGHeroInstance & hero);

/// Asks a computer player for each open choice exactly once, however often its heroes are looked through.
class DLL_LINKAGE HeroChoiceAsker
{
	std::map<ObjectInstanceID, QueryID> asked;

public:
	/// Returns whether the receiver has been asked now.
	bool ask(CGameInterface & receiver, const CGHeroInstance & hero);
};
