/*
 * NewHorizonsOptionsTab.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "OptionsTabBase.h"
#include "../../lib/LeadershipMode.h"

class NewHorizonsOptionsRow;

/// "NH Options" lobby tab: New Horizons match rules chosen before a new game
/// starts. Read-only for saved games and in the in-game scenario information.
///
/// The tab is a vertical list of rows (see NewHorizonsOptionsRows.h). To add a
/// match rule, add its ExtraOptionsInfo request field, then append one
/// `addRow(...)` call in buildRows() with a NewHorizonsToggleRow or
/// NewHorizonsSliderRow definition and its text IDs.
class NewHorizonsOptionsTab : public OptionsTabBase
{
	static constexpr int FIRST_ROW_Y = 92;
	int nextRowY = FIRST_ROW_Y;
	std::vector<std::shared_ptr<NewHorizonsOptionsRow>> rows;

	void buildRows();
	template<typename Row, typename Definition>
	void addRow(Definition definition);
	void addLeadershipRow();
	void addNeutralArmyRow();
	void addGovernorsRow();
	void addMarchRow();

public:
	NewHorizonsOptionsTab();
	void recreate(bool campaign = false) override;

	/// Modes offered on the New Game slider (Off and Soft). Hard stays behind
	/// the NH_DEV_LEADERSHIP_HARD=1 developer flag until its admission rules land.
	static std::vector<LeadershipMode> selectableModes();
	/// Headless/test starts: `--leadership-mode=no|soft|hard` (session.leadershipMode),
	/// `--governors=on|off` (session.governors) and `--days-march=on|off`
	/// (session.daysMarch) fill the new-game request before the game starts.
	/// Hard needs no flag here.
	static void applyCommandLineRequest();
};
