/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TournamentOptions.h"
#include "NewHorizonsOptionsLayout.h"
#include "CSelectionBase.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/Slider.h"
#include "../widgets/TextControls.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace
{
std::string translated(const std::string & textId)
{
	return LIBRARY->generaltexth->translate(textId);
}

std::string withNumber(const std::string & textId, int number)
{
	auto text = MetaString::createFromTextID(textId);
	text.replaceNumber(number);
	return text.toString(&GAME->translator());
}

std::string intervalText(const std::optional<int32_t> & interval)
{
	constexpr int DAYS_IN_WEEK = 7;
	constexpr int DAYS_IN_MONTH = 28;
	if(!interval)
		return translated("vcmi.tournament.lobby.interval.custom");
	if(*interval == DAYS_IN_MONTH)
		return translated("vcmi.tournament.lobby.interval.month");
	if(*interval == DAYS_IN_WEEK)
		return translated("vcmi.tournament.lobby.interval.week");
	return withNumber("vcmi.tournament.lobby.interval.weeks", *interval / DAYS_IN_WEEK);
}

std::string scheduleSummary(const tournament::Request & request)
{
	std::string days;
	for(const auto day : request.days)
		days += (days.empty() ? "" : ", ") + std::to_string(day);
	auto text = MetaString::createFromTextID("vcmi.tournament.lobby.summary");
	text.replaceNumber(request.fights());
	text.replaceRawString(days);
	return text.toString(&GAME->translator());
}
}

TournamentOptionsRow::TournamentOptionsRow(Point origin)
	: NewHorizonsOptionsRow(origin)
{
	using namespace newHorizonsOptionsLayout;
	OBJECT_CONSTRUCTION;
	pos.w = WIDTH;
	pos.h = height();
	const auto name = translated("vcmi.optionsTab.tournament.title");
	toggle = std::make_shared<CToggleButton>(Point(0, 0), AnimationPath::builtin("lobby/checkbox"),
		CButton::tooltip(name, "{" + name + "}\n\n" + translated("vcmi.optionsTab.tournament.help")));
	toggle->addCallback([](bool on)
	{
		submit([on](ExtraOptionsInfo & info)
		{
			info.tournament = on ? std::optional(tournament::Request::withDefaults()) : std::nullopt;
		});
	});
	title = std::make_shared<CLabel>(TOGGLE_TEXT_X, 3, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, name);
	summary = std::make_shared<CMultiLineLabel>(Rect(TOGGLE_TEXT_X, TOGGLE_HELP_Y, WIDTH - TOGGLE_TEXT_X, ONE_LINE_HELP),
		FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE);
	constexpr int BUTTON_WIDTH = 102; // config/widgets/buttons/nhOptionsRestore.json
	schedule = std::make_shared<CButton>(Point(WIDTH - BUTTON_WIDTH, TOURNAMENT_BUTTON_Y), AnimationPath::builtin("nhOptionsRestore"),
		CButton::tooltipLocalized("vcmi.tournament.lobby.schedule"), []()
	{
		const auto * start = SEL ? SEL->getStartInfo() : nullptr;
		if(start && start->extraOptionsInfo.tournament)
			ENGINE->windows().createAndPushWindow<TournamentScheduleWindow>(tournament::FightSchedule(*start->extraOptionsInfo.tournament));
	});
	schedule->setTextOverlay(translated("vcmi.tournament.lobby.schedule.hover"), FONT_SMALL, Colors::YELLOW);
}

int TournamentOptionsRow::height() const
{
	return newHorizonsOptionsLayout::toggleRowHeight(newHorizonsOptionsLayout::ONE_LINE_HELP);
}

void TournamentOptionsRow::refresh(const StartInfo & start, bool editable)
{
	const auto & request = start.extraOptionsInfo.tournament;
	toggle->setSelectedSilent(request.has_value());
	toggle->block(!editable);
	schedule->block(!editable || !request);
	const auto text = request ? scheduleSummary(*request) : translated("vcmi.tournament.lobby.off");
	if(summary->getText() != text)
		summary->setText(text);
}

TournamentScheduleWindow::TournamentScheduleWindow(tournament::FightSchedule initial)
	: CWindowObject(BORDERED)
	, schedule(std::move(initial))
{
	OBJECT_CONSTRUCTION;
	constexpr int MARGIN = 22;
	constexpr int CONTROL_X = 104;
	constexpr int ROW = 26;
	const auto & seats = SEL->getStartInfo()->playerInfos;
	for(const auto & [color, seat] : seats)
		if(!seat.isControlledByHuman())
			rivals.push_back(color);
	const bool choosesRival = rivals.size() > 1;
	const auto fightCount = schedule.getRequest().fights();

	pos.w = 420;
	pos.h = 174 + (choosesRival ? 2 : 1) * (ROW + 6) + fightCount * ROW;
	updateShadow();
	center();
	backgroundTexture = std::make_shared<FilledTexturePlayerColored>(Rect(0, 0, pos.w, pos.h));
	backgroundTexture->setPlayerColor(PlayerColor(1));

	const auto addLabel = [this](int x, int y, const std::string & text)
	{
		labels.push_back(std::make_shared<CLabel>(x, y, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::YELLOW, text));
	};
	labels.push_back(std::make_shared<CLabel>(pos.w / 2, 22, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, translated("vcmi.optionsTab.tournament.title")));
	explanation = std::make_shared<CMultiLineLabel>(Rect(MARGIN, 38, pos.w - 2 * MARGIN, 34), FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE,
		translated("vcmi.tournament.lobby.explanation"));

	int y = 92;
	addLabel(MARGIN, y, translated("vcmi.tournament.lobby.format"));
	formats = std::make_shared<CToggleGroup>(nullptr);
	for(size_t index = 0; index < tournament::FORMATS.size(); ++index)
	{
		const auto fights = tournament::FORMATS[index];
		auto button = std::make_shared<CToggleButton>(Point(CONTROL_X + static_cast<int>(index) * 98, y - 16), AnimationPath::builtin("buttonBlue80"),
			CButton::tooltip(withNumber("vcmi.tournament.lobby.bestOf", fights)));
		button->setTextOverlay(withNumber("vcmi.tournament.lobby.bestOf", fights), FONT_SMALL, Colors::WHITE);
		formats->addToggle(fights, button);
	}
	formats->setSelected(fightCount);
	formats->addCallback([this](int fights) { changeFormat(fights); });
	y += ROW + 6;

	if(choosesRival)
	{
		addLabel(MARGIN, y, translated("vcmi.tournament.lobby.rival"));
		const auto help = CButton::tooltip(translated("vcmi.tournament.lobby.rival"), translated("vcmi.tournament.lobby.rival.help"));
		rivalButtons.push_back(std::make_shared<CButton>(Point(CONTROL_X, y - 8), AnimationPath::builtin("SCNRBLF.DEF"), help, [this]() { changeRival(-1); }));
		rivalButtons.push_back(std::make_shared<CButton>(Point(pos.w - MARGIN - 16, y - 8), AnimationPath::builtin("SCNRBRT.DEF"), help, [this]() { changeRival(1); }));
		rivalName = std::make_shared<CLabel>((CONTROL_X + pos.w - MARGIN) / 2, y, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
		y += ROW + 6;
	}

	addLabel(MARGIN, y, translated("vcmi.tournament.lobby.interval"));
	const auto intervalHelp = CButton::tooltip(translated("vcmi.tournament.lobby.interval"), translated("vcmi.tournament.lobby.interval.help"));
	intervalButtons.push_back(std::make_shared<CButton>(Point(CONTROL_X, y - 8), AnimationPath::builtin("SCNRBLF.DEF"), intervalHelp, [this]() { changeInterval(-1); }));
	intervalButtons.push_back(std::make_shared<CButton>(Point(pos.w - MARGIN - 16, y - 8), AnimationPath::builtin("SCNRBRT.DEF"), intervalHelp, [this]() { changeInterval(1); }));
	intervalName = std::make_shared<CLabel>((CONTROL_X + pos.w - MARGIN) / 2, y, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE,
		intervalText(schedule.getInterval()));
	y += ROW + 6;

	for(int fight = 0; fight < fightCount; ++fight)
	{
		addLabel(MARGIN, y, withNumber("vcmi.tournament.lobby.fight", fight + 1));
		// With an interval the later fights follow the first one.
		if(fight == 0 || !schedule.getInterval())
		{
			const int lastDay = schedule.getInterval() ? schedule.latestDay(0) : tournament::LAST_OFFERED_DAY;
			sliders.push_back(std::make_shared<CSlider>(Point(CONTROL_X, y - 8), 176, [this, fight](int position)
			{
				schedule.setDay(fight, position + tournament::FIRST_POSSIBLE_DAY);
				refreshDays();
				submit();
			}, 1, lastDay - tournament::FIRST_POSSIBLE_DAY + 1, 0, Orientation::HORIZONTAL, CSlider::BLUE));
			sliders.back()->setScrollBounds(Rect(-CONTROL_X, -5, pos.w, ROW));
		}
		days.push_back(std::make_shared<CLabel>(pos.w - MARGIN, y, FONT_SMALL, ETextAlignment::CENTERRIGHT, Colors::WHITE));
		y += ROW;
	}
	buttonOk = std::make_shared<CButton>(Point(pos.w / 2 - 32, pos.h - 44), AnimationPath::builtin("IOKAY.DEF"), CButton::tooltip(),
		[this]() { close(); }, EShortcut::GLOBAL_RETURN);
	refreshDays();
	refreshRival();
}

void TournamentScheduleWindow::submit() const
{
	NewHorizonsOptionsRow::submit([this](ExtraOptionsInfo & info) { info.tournament = schedule.getRequest(); });
}

void TournamentScheduleWindow::refreshDays()
{
	constexpr int DAYS_IN_WEEK = 7;
	for(size_t fight = 0; fight < days.size(); ++fight)
	{
		const int day = schedule.getRequest().days.at(fight);
		const int position = std::min(day, tournament::LAST_OFFERED_DAY) - tournament::FIRST_POSSIBLE_DAY;
		if(fight < sliders.size() && sliders[fight]->getValue() != position)
			sliders[fight]->scrollTo(position, false);
		auto text = MetaString::createFromTextID("vcmi.tournament.lobby.day");
		text.replaceNumber(day);
		text.replaceNumber((day - 1) / DAYS_IN_WEEK + 1);
		days[fight]->setText(text.toString(&GAME->translator()));
	}
}

void TournamentScheduleWindow::refreshRival()
{
	if(!rivalName)
		return;
	const auto & rival = schedule.getRequest().rival;
	const auto chosen = rival && vstd::contains(rivals, *rival) ? *rival : rivals.front();
	rivalName->setText(translated("vcmi.capitalColors." + std::to_string(chosen.getNum())));
}

void TournamentScheduleWindow::changeFormat(int fights)
{
	if(fights == schedule.getRequest().fights())
		return;
	auto changed = schedule;
	changed.setFights(fights);
	reopen(std::move(changed));
}

void TournamentScheduleWindow::changeInterval(int step)
{
	const auto choices = tournament::FightSchedule::choices();
	const auto count = static_cast<int>(choices.size());
	const auto current = static_cast<int>(std::ranges::find(choices, schedule.getInterval()) - choices.begin());
	auto changed = schedule;
	changed.setInterval(choices.at((current + step + count) % count));
	reopen(std::move(changed));
}

void TournamentScheduleWindow::reopen(tournament::FightSchedule changed)
{
	schedule = changed;
	submit();
	close();
	ENGINE->windows().createAndPushWindow<TournamentScheduleWindow>(std::move(changed));
}

void TournamentScheduleWindow::changeRival(int step)
{
	const auto & rival = schedule.getRequest().rival;
	const auto found = rival ? std::ranges::find(rivals, *rival) : rivals.begin();
	const auto count = static_cast<int>(rivals.size());
	const auto current = found == rivals.end() ? 0 : static_cast<int>(found - rivals.begin());
	schedule.setRival(rivals.at((current + step + count) % count));
	refreshRival();
	submit();
}
