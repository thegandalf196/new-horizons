/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CCreatureWindow.h"
#include "CreatureUnitView.h"
#include "LeadershipEfficiencyRow.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../widgets/Images.h"
#include "../widgets/LeadershipEfficiencyPresentation.h"
#include "../widgets/MiscWidgets.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/texts/MetaString.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include <boost/algorithm/string/replace.hpp>

void CStackWindow::MainSection::addLeadershipReadout(int rowY, const CGHeroInstance * hero,
	const CStack * stack, CreatureID creature, int64_t count)
{
	if(!stack && hero && newHorizonsHeroes::hardLeadership::active(*hero))
	{
		addHardLeadershipReadout(rowY, *hero, creature, count);
		return;
	}
	if(stack)
		count = stack->getCount();
	const auto battle = stack && stack->getBattle() && GAME->interface() && GAME->interface()->cb
		? GAME->interface()->cb->getBattle(stack->getBattle()->getBattleID()) : nullptr;
	const auto readout = battle ? battle->battleLeadershipReadout(stack)
		: newHorizonsHeroes::leadershipStackReadout(hero, creature, count, nullptr, hero);
	if(readout.active && leadershipPresentation::reducedEfficiency(readout.efficiency))
		leadershipEfficiencyPercent = leadershipPresentation::compactPercent(readout.efficiency);

	auto value = LIBRARY->generaltexth->translate("new-horizons.leadership.readout.costCapacity");
	boost::replace_all(value, "%REQUIREMENT%", std::to_string(readout.requirement));
	boost::replace_all(value, "%COUNT%", std::to_string(readout.count));
	boost::replace_all(value, "%CAPACITY%", std::to_string(readout.capacity));
	// A narrow row keeps the Requirement alone; the right-click detail keeps the count and capacity.
	addStatLabel(EStat::LEADERSHIP, !readout.active ? "--"
		: statValueFits(EStat::LEADERSHIP, value) ? value : std::to_string(readout.requirement));
	auto hover = LIBRARY->generaltexth->translate("new-horizons.leadership.readout.label");
	boost::replace_all(hover, "%REQUIREMENT%", std::to_string(readout.requirement));
	leadershipArea = std::make_shared<LRClickableAreaWText>(Rect(114, rowY, 194, 20),
		hover, leadershipPresentation::detailText(readout));

	// Leadership Efficiency, immediately below Leadership Cost (canon #efficiency-presentation).
	if(!readout.active)
	{
		addStatLabel(EStat::LEADERSHIP_EFFICIENCY, "--");
		return;
	}
	const auto row = leadershipEfficiencyRow::describe(readout.count, readout.capacity, readout.efficiency, readout.bypassed);
	// A narrow row drops the decimal, then shortens the name; the hover and help keep both whole.
	auto shown = row.value == "100%" || statValueFits(EStat::LEADERSHIP_EFFICIENCY, row.value) ? row.value
		: leadershipEfficiencyRow::wholePercentText(readout.efficiency);
	if(!statValueFits(EStat::LEADERSHIP_EFFICIENCY, shown))
		statNames[static_cast<size_t>(EStat::LEADERSHIP_EFFICIENCY)] = "Leadership Eff.";
	addStatLabel(EStat::LEADERSHIP_EFFICIENCY, shown);
	leadershipEfficiencyArea = std::make_shared<LRClickableAreaWText>(
		Rect(114, statIconY(EStat::LEADERSHIP_EFFICIENCY), 194, 20),
		"Leadership Efficiency: " + row.value, row.help);
}

void CStackWindow::MainSection::addHardLeadershipReadout(int rowY, const CGHeroInstance & hero,
	CreatureID creature, int64_t count)
{
	namespace hard = newHorizonsHeroes::hardLeadership;
	// Hard Leadership: the Requirement is a placement cost; the row below shows
	// the maximum stack size, or the distinct "Over limit" state.
	const auto readout = newHorizonsHeroes::leadershipStackReadout(&hero, creature, count, nullptr, &hero);
	const auto maximum = hard::maximum(hero, creature, hard::slotsOf(hero));
	const auto replaceAll = [&](std::string text)
	{
		boost::replace_all(text, "%REQUIREMENT%", std::to_string(readout.requirement));
		boost::replace_all(text, "%COUNT%", std::to_string(count));
		boost::replace_all(text, "%CAPACITY%", std::to_string(maximum));
		boost::replace_all(text, "%MAXIMUM%", std::to_string(maximum));
		boost::replace_all(text, "%BASE_LEADERSHIP%", std::to_string(readout.baseLeadership));
		boost::replace_all(text, "%EFFECTIVE_LEADERSHIP%", std::to_string(readout.effectiveLeadership));
		return text;
	};
	const auto translate = [](const char * id) { return LIBRARY->generaltexth->translate(id); };
	// The narrow value column holds numbers only: the cost row shows the Requirement,
	// and the second row is relabelled "Maximum Stack" (or "Over limit" with count/maximum).
	addStatLabel(EStat::LEADERSHIP, readout.active ? std::to_string(readout.requirement) : "--");
	const auto detail = replaceAll(translate("new-horizons.leadership.hard.maximum.detail"));
	leadershipArea = std::make_shared<LRClickableAreaWText>(Rect(114, rowY, 194, 20),
		replaceAll(translate("new-horizons.leadership.readout.label")), detail);
	const bool over = count > maximum;
	statNames.at(static_cast<size_t>(EStat::LEADERSHIP_EFFICIENCY)) = over
		? translate("new-horizons.leadership.hard.overLimit.label") : translate("new-horizons.leadership.hard.maximum.row");
	// A real army stack shows its count of the maximum; a recruit view has none.
	const bool hasStack = parent->info->stackNode && parent->info->stackNode != parent->fakeNode.get();
	addStatLabel(EStat::LEADERSHIP_EFFICIENCY, leadershipEfficiencyRow::hardMaximumText(count, maximum, hasStack || over));
	const auto hover = over ? translate("new-horizons.leadership.hard.overLimit.label")
		: replaceAll(translate("new-horizons.leadership.hard.maximum.label"));
	const auto help = over ? hard::overLimitDetail({SlotID(), creature, count, maximum}).toString(LIBRARY->generaltexth.get())
		: detail;
	leadershipEfficiencyArea = std::make_shared<LRClickableAreaWText>(
		Rect(114, statIconY(EStat::LEADERSHIP_EFFICIENCY), 194, 20), hover, help);
}

void CStackWindow::MainSection::show(Canvas & canvas)
{
	CWindowSection::show(canvas);
	// Animated creature previews repaint their whole portrait on ordinary frames.
	drawLeadershipBadge(canvas);
}

void CStackWindow::MainSection::showAll(Canvas & canvas)
{
	CWindowSection::showAll(canvas);
	drawLeadershipBadge(canvas);
}

void CStackWindow::MainSection::drawLeadershipBadge(Canvas & canvas)
{
	if(leadershipEfficiencyPercent && animation)
	{
		const auto role = leadershipPresentation::BadgeRole::PORTRAIT;
		const auto size = leadershipPresentation::badgeSize(role);
		leadershipPresentation::drawBadge(canvas,
			Point(animation->pos.x + animation->pos.w - size.width - 1, animation->pos.y + 1),
			*leadershipEfficiencyPercent, role);
	}
}
