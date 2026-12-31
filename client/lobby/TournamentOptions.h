/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "NewHorizonsOptionsRows.h"
#include "../windows/CWindowObject.h"
#include "../../lib/tournament/FightSchedule.h"

class CButton;
class CLabel;
class CMultiLineLabel;
class CSlider;
class CToggleGroup;
class FilledTexturePlayerColored;

/// The Tournament line of the NH Options tab in saved and running games: a checkbox and the schedule, both read-only.
class TournamentOptionsRow final : public NewHorizonsOptionsRow
{
	std::shared_ptr<CToggleButton> toggle;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<CMultiLineLabel> summary;

public:
	explicit TournamentOptionsRow(Point origin);
	int height() const override;
	void refresh(const StartInfo & start, bool editable) override;
};

/// Format, days of the fights and, on a map with more seats, the rival. Every change goes to the lobby at once.
/// The rules of the days are in tournament::FightSchedule; a slider stands only where a day can be moved.
class TournamentScheduleWindow final : public CWindowObject
{
	tournament::FightSchedule schedule;
	std::vector<PlayerColor> rivals;

	std::shared_ptr<FilledTexturePlayerColored> backgroundTexture;
	std::vector<std::shared_ptr<CLabel>> labels;
	std::shared_ptr<CMultiLineLabel> explanation;
	std::shared_ptr<CToggleGroup> formats;
	std::shared_ptr<CLabel> rivalName;
	std::vector<std::shared_ptr<CButton>> rivalButtons;
	std::shared_ptr<CLabel> intervalName;
	std::vector<std::shared_ptr<CButton>> intervalButtons;
	std::vector<std::shared_ptr<CSlider>> sliders;
	std::vector<std::shared_ptr<CLabel>> days;
	std::shared_ptr<CToggleButton> heroReturns;
	std::shared_ptr<CButton> buttonOk;

	void submit() const;
	void refreshDays();
	void refreshRival();
	void changeFormat(int fights);
	void changeInterval(int step);
	void reopen(tournament::FightSchedule changed);
	void changeRival(int step);

public:
	explicit TournamentScheduleWindow(tournament::FightSchedule schedule);

	/// Opens the window for the tournament of the current lobby, if it has one.
	static void openForLobby();
};
