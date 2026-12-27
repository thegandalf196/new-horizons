/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "NewHorizonsOptionsRows.h"
#include "../windows/CWindowObject.h"
#include "../../lib/tournament/Tournament.h"

class CButton;
class CLabel;
class CMultiLineLabel;
class CSlider;
class CToggleGroup;
class FilledTexturePlayerColored;

/// The Tournament line of the NH Options tab: a checkbox, the chosen schedule and the button that changes it.
class TournamentOptionsRow final : public NewHorizonsOptionsRow
{
	std::shared_ptr<CToggleButton> toggle;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<CMultiLineLabel> summary;
	std::shared_ptr<CButton> schedule;

public:
	explicit TournamentOptionsRow(Point origin);
	int height() const override;
	void refresh(const StartInfo & start, bool editable) override;
};

/// Format, day of each fight and, on a map with more seats, the rival. Every change goes to the lobby at once.
class TournamentScheduleWindow final : public CWindowObject
{
	/// Latest day the sliders offer: the end of the sixth month.
	static constexpr int LAST_OFFERED_DAY = 168;

	tournament::Request request;
	std::vector<PlayerColor> rivals;

	std::shared_ptr<FilledTexturePlayerColored> backgroundTexture;
	std::vector<std::shared_ptr<CLabel>> labels;
	std::shared_ptr<CMultiLineLabel> explanation;
	std::shared_ptr<CToggleGroup> formats;
	std::shared_ptr<CLabel> rivalName;
	std::vector<std::shared_ptr<CButton>> rivalButtons;
	std::vector<std::shared_ptr<CSlider>> sliders;
	std::vector<std::shared_ptr<CLabel>> days;
	std::shared_ptr<CButton> buttonOk;

	void submit() const;
	void refreshDays();
	void refreshRival();
	void changeFormat(int fights);
	void changeRival(int step);

public:
	explicit TournamentScheduleWindow(tournament::Request request);
};
