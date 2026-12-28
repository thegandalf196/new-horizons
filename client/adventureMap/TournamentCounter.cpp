/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TournamentCounter.h"

#include "CInfoBar.h"

#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../render/Colors.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/texts/MetaString.h"
#include "../../lib/tournament/Tournament.h"

namespace
{
constexpr Point CORNER_SIZE(150, 40);

/// The field of the panel stands exactly above the one of the date bar, and has the line of the info box's fields.
constexpr int FIELD_LEFT = 5;
constexpr int FIELD_WIDTH = 179;
constexpr int FIELD_HEIGHT = 32;
constexpr ColorRGBA FIELD_LINE(107, 90, 74);

constexpr int LINE_DISTANCE = 14;
constexpr int CORNER_LINE_DISTANCE = 16;

std::string scoreText(const tournament::Match & match, PlayerColor player)
{
	auto text = MetaString::createFromTextID("vcmi.tournament.score");
	text.replaceNumber(match.wins(player));
	text.replaceNumber(match.wins(match.rivalOf(player)));
	return text.toString(&GAME->translator());
}

std::string nextFightText(const tournament::Match & match, int today)
{
	const auto days = match.daysUntilNextFight(today);
	if(!days)
		return {};
	if(*days <= 1)
		return MetaString::createFromTextID(*days == 1 ? "vcmi.tournament.counter.tomorrow" : "vcmi.tournament.counter.today").toString(&GAME->translator());
	auto text = MetaString::createFromTextID("vcmi.tournament.counter.days");
	text.replaceNumber(*days);
	return text.toString(&GAME->translator());
}

std::string scheduleText(const tournament::Match & match, PlayerColor player)
{
	MetaString text;
	text.appendTextID("vcmi.tournament.counter.help");
	text.replaceNumber(static_cast<int64_t>(match.getDays().size()));
	text.replaceNumber(match.winsNeeded());
	text.appendEOL();
	size_t fight = 0;
	for(const auto & attempt : match.getAttempts())
	{
		text.appendEOL();
		text.appendTextID(attempt.winner == player ? "vcmi.tournament.counter.won"
			: attempt.winner == match.rivalOf(player) ? "vcmi.tournament.counter.lost" : "vcmi.tournament.counter.draw");
		text.replaceNumber(static_cast<int64_t>(fight) + 1);
		text.replaceNumber(attempt.day);
		if(attempt.winner.isValidPlayer())
			++fight;
	}
	for(; match.nextFight() && fight < match.getDays().size(); ++fight)
	{
		text.appendEOL();
		text.appendTextID("vcmi.tournament.counter.planned");
		text.replaceNumber(static_cast<int64_t>(fight) + 1);
		text.replaceNumber(fight == *match.nextFight() ? *match.nextFightDay() : match.getDays()[fight]);
	}
	text.appendEOL();
	text.appendEOL();
	text.appendTextID(match.heroesReturn() ? "vcmi.tournament.counter.heroReturns" : "vcmi.tournament.counter.heroLost");
	return text.toString(&GAME->translator());
}
}

TournamentCounter::TournamentCounter(const Rect & area, const Rect & field, const ColorRGBA & fieldLine)
	: CIntObject(TIME, area.topLeft())
	, areaHeight(area.h)
{
	OBJECT_CONSTRUCTION;
	pos.w = area.w;
	pos.h = area.h;
	const Rect whole(Point(0, 0), area.dimensions());
	background = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), whole);
	frame = std::make_shared<TransparentFilledRectangle>(field, ColorRGBA(0, 0, 0, 64), fieldLine);
	score = std::make_shared<CLabel>(area.w / 2, 0, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW);
	nextFight = std::make_shared<CLabel>(area.w / 2, 0, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
	help = std::make_shared<LRClickableAreaWText>(whole);
	// The status bar keeps this text while the pointer rests here, so it names no day.
	help->hoverText = MetaString::createFromTextID("vcmi.tournament.counter.hover").toString(&GAME->translator());
}

TournamentCounter::TournamentCounter(const Point & corner)
	: TournamentCounter(Rect(corner, CORNER_SIZE), Rect(Point(0, 0), CORNER_SIZE), Colors::METALLIC_GOLD)
{
	refresh();
}

TournamentCounter::TournamentCounter(const Rect & area, std::shared_ptr<CInfoBar> box)
	: TournamentCounter(area, Rect(FIELD_LEFT, (area.h - FIELD_HEIGHT) / 2, FIELD_WIDTH, FIELD_HEIGHT), FIELD_LINE)
{
	infoBar = std::move(box);
	refresh();
}

void TournamentCounter::fitToInfoBar()
{
	const int height = std::min(areaHeight, infoBar->frameTop() - pos.y);
	if(height == pos.h)
		return;
	pos.h = height;
	background->pos.h = height;
	help->pos.h = height;
	frame->moveBy(Point(0, pos.y + (height - frame->pos.h) / 2 - frame->pos.y));
	placeLines();
	redraw();
}

void TournamentCounter::placeLines()
{
	// A decided match has no next fight, and its score stands alone.
	const int middle = pos.y + pos.h / 2;
	const int distance = nextFight->getText().empty() ? 0 : infoBar ? LINE_DISTANCE : CORNER_LINE_DISTANCE;
	score->moveTo(Point(score->pos.x, middle - distance / 2));
	nextFight->moveTo(Point(nextFight->pos.x, middle + distance / 2));
}

void TournamentCounter::refresh()
{
	const auto & game = *GAME->interface()->cb;
	const auto * match = game.getTournament();
	const auto player = GAME->interface()->playerID;
	if(!match || !match->isSide(player))
		return;
	help->text = scheduleText(*match, player);
	if(infoBar)
		fitToInfoBar();
	// A changed label draws the whole counter, which refreshes it again: a label that is up to date must stay untouched.
	const auto update = [](CLabel & label, const std::string & text)
	{
		if(label.getText() != text)
			label.setText(text);
	};
	update(*nextFight, nextFightText(*match, game.getCalendar().getCurrentDay()));
	placeLines();
	update(*score, scoreText(*match, player));
}

void TournamentCounter::showAll(Canvas & to)
{
	// Below an open window there are no ticks, and the score may have changed.
	refresh();
	CIntObject::showAll(to);
}

void TournamentCounter::show(Canvas & to)
{
	// The map repaints the corner in every frame.
	if(!infoBar)
		showAll(to);
}

void TournamentCounter::tick(uint32_t)
{
	refresh();
}
