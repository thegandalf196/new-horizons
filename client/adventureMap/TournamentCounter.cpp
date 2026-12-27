/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TournamentCounter.h"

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
constexpr Point SIZE(150, 40);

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
	return text.toString(&GAME->translator());
}
}

TournamentCounter::TournamentCounter(const Point & position)
	: CIntObject(TIME, position)
{
	OBJECT_CONSTRUCTION;
	pos.w = SIZE.x;
	pos.h = SIZE.y;
	const Rect area(Point(0, 0), SIZE);
	background = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), area);
	frame = std::make_shared<TransparentFilledRectangle>(area, ColorRGBA(0, 0, 0, 64), Colors::METALLIC_GOLD);
	score = std::make_shared<CLabel>(SIZE.x / 2, 12, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW);
	nextFight = std::make_shared<CLabel>(SIZE.x / 2, 28, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
	help = std::make_shared<LRClickableAreaWText>(area);
	// The status bar keeps this text while the pointer rests here, so it names no day.
	help->hoverText = MetaString::createFromTextID("vcmi.tournament.counter.hover").toString(&GAME->translator());
	refresh();
}

void TournamentCounter::refresh()
{
	const auto & game = *GAME->interface()->cb;
	const auto * match = game.getTournament();
	const auto player = GAME->interface()->playerID;
	if(!match || !match->isSide(player))
		return;
	const auto update = [](CLabel & label, const std::string & text)
	{
		if(label.getText() != text)
			label.setText(text);
	};
	update(*score, scoreText(*match, player));
	update(*nextFight, nextFightText(*match, game.getCalendar().getCurrentDay()));
	help->text = scheduleText(*match, player);
}

void TournamentCounter::showAll(Canvas & to)
{
	// Below an open window there are no ticks, and the score may have changed.
	refresh();
	CIntObject::showAll(to);
}

void TournamentCounter::show(Canvas & to)
{
	showAll(to);
}

void TournamentCounter::tick(uint32_t)
{
	refresh();
}
