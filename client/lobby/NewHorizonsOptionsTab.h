/*
 * NewHorizonsOptionsTab.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "OptionsTabBase.h"

class NewHorizonsOptionsRow;

/// The New Horizons match rules in the scenario information of a running game, where they are fixed.
/// A new game chooses them in the Options window of the lobby (LobbyOptionsWindow).
class NewHorizonsOptionsTab : public OptionsTabBase
{
	int nextRowY;
	std::vector<std::shared_ptr<NewHorizonsOptionsRow>> rows;

	template<typename Row, typename... Definition>
	void addRow(Definition... definition);

public:
	NewHorizonsOptionsTab();
	void recreate(bool campaign = false) override;

	/// Headless/test starts: `--leadership-mode=no|soft|hard` (session.leadershipMode),
	/// `--governors=on|off` (session.governors), `--days-march=on|off`
	/// (session.daysMarch), `--caravans=on|off` (session.caravans) and
	/// `--fog-of-war=on|off` (session.fogOfWar) fill the new-game request before the game starts.
	/// So do `--tournament=3|5|7` (session.tournament) and `--tournament-days=14,28,42` (session.tournamentDays)
	/// and `--tournament-return=on|off` (session.tournamentReturn).
	static void applyCommandLineRequest();
};
