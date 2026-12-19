/* Part of VCMI / New Horizons. GPL v2.0 or later; see license.txt. */
#include "StdInc.h"
#include "StackInfoBasicPanel.h"
#include "SylvanAmbushPresentation.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/battle/NewHorizonsForestAmbush.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"
void StackInfoBasicPanel::appendActionStatus()
{
	const auto translate = [](const std::string & key) { return LIBRARY->generaltexth->translate(key); };
	const auto pack = sylvanAmbushPresentation::huntingPackTooltip(displayedStatus.sylvanHuntingPackRounds, translate);
	if(displayedStatus.defend.defending)
	{
		const auto badge = !pack.empty() ? translate("new-horizons.combat.sylvanAmbush.huntingPack.badge")
			: displayedStatus.defend.bulwark ? "BULWARK"
			: displayedStatus.defend.holding ? "HOLDING" : "DEFEND";
		auto tooltip = newHorizonsBattleStatus::defendStatusTooltip(displayedStatus.defend);
		if(displayedStatus.battlecraftWait)
			tooltip += "\n\n" + newHorizonsBattleStatus::battlecraftWaitTooltip(*displayedStatus.battlecraftWait);
		if(!pack.empty())
			tooltip += "\n\n" + pack;
		labels.push_back(std::make_shared<CLabel>(8, 155, EFonts::FONT_TINY, ETextAlignment::TOPLEFT, Colors::YELLOW, badge));
		statusTooltips.push_back(std::make_shared<LRClickableAreaWText>(Rect(7, 153, 39, 13), tooltip, tooltip));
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
			: displayedStatus.forestAmbush.concealed ? "HIDDEN"
			: displayedStatus.sylvanConcealed ? translate("new-horizons.combat.sylvanAmbush.badge.concealed")
			: displayedStatus.forestAmbush.shotPending ? "AMBUSH"
			: displayedStatus.sylvanStrikeReady ? translate("new-horizons.combat.sylvanAmbush.badge.strike")
			: displayedStatus.overwatchRange > 0 ? "WATCH" : "WAIT";
		labels.push_back(std::make_shared<CLabel>(8, 155, EFonts::FONT_TINY, ETextAlignment::TOPLEFT,
			Colors::YELLOW, badge));
		statusTooltips.push_back(std::make_shared<LRClickableAreaWText>(Rect(7, 153, 39, 13), tooltip, tooltip));
	}
}
