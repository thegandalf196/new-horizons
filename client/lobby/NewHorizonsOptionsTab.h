/*
 * NewHorizonsOptionsTab.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "OptionsTabBase.h"
#include "NewHorizonsLobbyDefaults.h"
#include "../../lib/LeadershipMode.h"

class CButton;
class CPicture;
class NewHorizonsOptionsRow;
struct StartInfo;

/// "NH Options" lobby tab: New Horizons match rules chosen before a new game
/// starts. Read-only for saved games and in the in-game scenario information.
///
/// The tab is a vertical list of rows (see NewHorizonsOptionsRows.h) above a fixed footer. To add a
/// match rule, add its ExtraOptionsInfo request field, then append one
/// `addRow(...)` call in buildRows() with a NewHorizonsToggleRow or
/// NewHorizonsSliderRow definition and its text IDs, and add the rule to
/// NewHorizonsLobbyDefaults so "Use as default" remembers it.
class NewHorizonsOptionsTab : public OptionsTabBase
{
	int nextRowY;
	std::vector<std::shared_ptr<NewHorizonsOptionsRow>> rows;
	/// Footer at the bottom of the panel, below its own line: "Use as default" and "Restore defaults".
	std::shared_ptr<CPicture> footerLine;
	/// "Use as default" checkbox; shown only where the options can be changed.
	std::shared_ptr<NewHorizonsOptionsRow> defaultsRow;
	/// "Restore defaults": drops every request, so each row shows its built-in default.
	std::shared_ptr<CButton> restoreButton;
	newHorizonsLobbyDefaults::LobbySession lobbyDefaults;

	void buildRows();
	template<typename Row, typename Definition>
	void addRow(Definition definition);
	void addLeadershipRow();
	void addNeutralArmyRow();
	void addRecruitmentGrowthRow();
	void addGovernorsRow();
	void addMarchRow();
	void addCaravansRow();
	void addFogOfWarRow();
	void addTournamentRow();
	void addFooterLine();
	void addDefaultsRow();
	void addRestoreButton();
	/// Request the stored default once per lobby, then keep it equal to the admitted options.
	void synchronizeLobbyDefaults(const StartInfo & start);

public:
	NewHorizonsOptionsTab();
	void recreate(bool campaign = false) override;

	/// Modes offered on the New Game slider, left to right: Off, Soft, Hard
	/// (NO, SOFT, HARD).
	static std::vector<LeadershipMode> selectableModes();
	/// Headless/test starts: `--leadership-mode=no|soft|hard` (session.leadershipMode),
	/// `--governors=on|off` (session.governors), `--days-march=on|off`
	/// (session.daysMarch), `--caravans=on|off` (session.caravans) and
	/// `--fog-of-war=on|off` (session.fogOfWar) fill the new-game request before the game starts.
	/// So do `--tournament=3|5|7` (session.tournament) and `--tournament-days=14,28,42` (session.tournamentDays).
	static void applyCommandLineRequest();
};
