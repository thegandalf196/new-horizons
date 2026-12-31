/* Part of VCMI / New Horizons. GPL v2.0 or later; see license.txt. */
#include "StdInc.h"
#include "StackInfoBasicPanel.h"
#include "SylvanAmbushPresentation.h"
#include "../render/Colors.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/battle/NewHorizonsForestAmbush.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"

void StackInfoBasicPanel::appendBadge(const std::string & text, const std::string & tooltip)
{
	// Badges stack from the top edge of the portrait; the creature count keeps the bottom edge.
	const Rect strip(PORTRAIT.x, PORTRAIT.y + badgeCount * BADGE_HEIGHT, PORTRAIT.w, BADGE_HEIGHT);
	physicalStatusIcons.push_back(std::make_shared<TransparentFilledRectangle>(strip, ColorRGBA(0, 0, 0, 160)));
	labels.push_back(std::make_shared<CLabel>(strip.x + strip.w / 2, strip.y + strip.h / 2, EFonts::FONT_TINY,
		ETextAlignment::CENTER, Colors::YELLOW, text, strip.w - 2));
	statusTooltips.push_back(std::make_shared<LRClickableAreaWText>(strip, tooltip, tooltip));
	++badgeCount;
}

void StackInfoBasicPanel::appendActionStatus()
{
	const auto translate = [](const std::string & key) { return LIBRARY->generaltexth->translate(key); };
	const auto pack = sylvanAmbushPresentation::huntingPackTooltip(displayedStatus.sylvanHuntingPackRounds, translate);
	if(displayedStatus.defend.defending)
	{
		const auto badge = !pack.empty() ? translate("new-horizons.combat.sylvanAmbush.huntingPack.badge")
			: displayedStatus.defend.holding ? translate("new-horizons.combat.stackBadge.holding")
			: translate("new-horizons.combat.stackBadge.defend");
		auto tooltip = newHorizonsBattleStatus::defendStatusTooltip(displayedStatus.defend);
		if(displayedStatus.battlecraftWait)
			tooltip += "\n\n" + newHorizonsBattleStatus::battlecraftWaitTooltip(*displayedStatus.battlecraftWait);
		if(!pack.empty())
			tooltip += "\n\n" + pack;
		appendBadge(badge, tooltip);
	}
	else if(displayedStatus.battlecraftWait || displayedStatus.overwatchRange > 0
		|| displayedStatus.forestAmbush.concealed || displayedStatus.forestAmbush.shotPending
		|| displayedStatus.sylvanConcealed || displayedStatus.sylvanStrikeReady || !pack.empty())
	{
		auto tooltip = displayedStatus.battlecraftWait
			? newHorizonsBattleStatus::battlecraftWaitTooltip(*displayedStatus.battlecraftWait) : std::string();
		if(displayedStatus.overwatchRange > 0)
			tooltip += "\n\nOverwatch ready: one 50%-damage ranged reaction when a legal enemy voluntarily enters range "
				+ std::to_string(displayedStatus.overwatchRange) + ". Ends at the delayed activation; once per round.";
		if(displayedStatus.forestAmbush.concealed)
			tooltip += "\n\nForest Ambush: concealed until the delayed activation. Hostile direct attacks and single-target spells cannot select this stack; area and indirect effects still apply. An incoming attack or any outgoing physical creature attack reveals it.";
		if(displayedStatus.forestAmbush.shotPending)
			tooltip += "\n\nForest Ambush: the first primary physical ranged strike in this delayed activation gains +"
				+ std::to_string(newHorizonsForestAmbush::FIRST_SHOT_LUCK)
				+ " Luck within normal limits. This bonus expires at activation end.";
		if(displayedStatus.sylvanConcealed)
			tooltip += "\n\n" + translate("new-horizons.combat.sylvanAmbush.concealed.title") + ": "
				+ translate("new-horizons.combat.sylvanAmbush.concealed.help");
		if(displayedStatus.sylvanStrikeReady)
			tooltip += "\n\n" + translate("new-horizons.combat.sylvanAmbush.strike.title") + ": "
				+ translate("new-horizons.combat.sylvanAmbush.strike.help");
		if(!pack.empty())
			tooltip += (tooltip.empty() ? "" : "\n\n") + pack;
		const std::string badge = !pack.empty() ? translate("new-horizons.combat.sylvanAmbush.huntingPack.badge")
			: displayedStatus.forestAmbush.concealed ? translate("new-horizons.combat.sylvanAmbush.badge.concealed")
			: displayedStatus.sylvanConcealed ? translate("new-horizons.combat.sylvanAmbush.badge.concealed")
			: displayedStatus.forestAmbush.shotPending ? translate("new-horizons.combat.sylvanAmbush.badge.strike")
			: displayedStatus.sylvanStrikeReady ? translate("new-horizons.combat.sylvanAmbush.badge.strike")
			: displayedStatus.overwatchRange > 0 ? translate("new-horizons.combat.stackBadge.overwatch")
			: translate("new-horizons.combat.stackBadge.wait");
		appendBadge(badge, tooltip);
	}
}
