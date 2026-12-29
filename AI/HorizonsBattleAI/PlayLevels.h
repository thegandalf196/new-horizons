/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/DifficultyChoices.h"
#include <map>

class CCallback;
class JsonNode;

namespace horizons
{
/// What the computer does better or worse with the chess piece of "Computer's Play", read from config/ai/horizons/play.json.
/// Everything else is the same on every piece and stands in the settings of the controllers.
struct DLL_LINKAGE PlayLevel
{
	std::map<int,int> heroTargets; ///< from this day on, so many heroes for a player with one town
	int heroesPerTown = 0;         ///< and so many more for each further town
	double secondArmy = 0;         ///< of the strongest army, in the towns, for another hero to lead an army too; 0 for never
	int routeDays = 0;             ///< how far ahead a hero looks for its way
	int followUps = 0;             ///< so many choices are weighed by what could be visited after them
	double hallDays = 0;           ///< days of income within which gold is kept for a hall
	int caravanDays = 0;           ///< on the road; 0 sends none
	double acceptRatio = 0;        ///< a guard's expected strength over the hero's power, at most
	double playerRatio = 0;        ///< the same for heroes and towns of other players
	double attackDays = 0;         ///< an enemy town or hero further away is left alone
	double lossShare = 0;          ///< scales the projected loss to the loss measured in headless games
	double tournamentGuardRatio = 0, tournamentRivalRatio = 0; ///< in place of `acceptRatio` in Tournament mode
	int dwellingDays = 0;          ///< there, how far ahead the towns save for a dwelling; 0 builds what can be paid today
	bool tradesAhead = false;      ///< and trade part of the way towards it
	double urgentShare = 0;        ///< there, troops worth this share of the hero's army are fetched at once

	double exposure = 0;           ///< weight of the enemy's answer to a move or an attack in battle
	bool waits = false;            ///< lets the enemy come
	bool blocksShooters = false;   ///< walks up to a shooter to keep it from shooting
	double heroActionShare = 0;    ///< least worth of a spell or an Order, as a share of the army

	explicit PlayLevel(const JsonNode & node);
	int heroTarget(int day, int towns) const;
};

/// The shipped levels, validated against their schema when first used.
DLL_LINKAGE const PlayLevel & playLevel(EComputerPlay piece);
/// The piece the computer player behind this callback plays, and its level.
DLL_LINKAGE EComputerPlay computerPlay(const CCallback & cb);
DLL_LINKAGE const PlayLevel & playLevel(const CCallback & cb);
/// One piece of the file: what its entry says, and the King's for the rest.
DLL_LINKAGE PlayLevel readPlayLevel(const JsonNode & levels, EComputerPlay piece);
}
