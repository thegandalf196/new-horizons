/*
 * CExchangeWindowNewHorizons.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "CExchangeWindow.h"

#include "ExchangeHeroPanel.h"
#include "ExchangeWindowLayout.h"
#include "HeroReadouts.h"

#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../widgets/Buttons.h"
#include "../widgets/CGarrisonInt.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"

#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"


void CExchangeWindow::createNewHorizonsLayout(QueryID queryID)
{
	using namespace exchangeLayout;
	const bool leadership = heroReadouts::showsLeadership(heroInst[0]);
	for(int side : {0, 1})
	{
		const CGHeroInstance * hero = heroInst[side];
		heroPanels[side] = std::make_shared<ExchangeHeroPanel>(hero, side, leadership);
		heroPanels[side]->setPortraitCallback([this, hero]()
		{
			if(getPickedArtifact() == nullptr)
				GAME->interface()->openHeroWindow(hero);
		});

		// The native equipment panel is drawn unscaled at its block; the artifact
		// places keep their hero-screen offsets (+65, +8) from that picture.
		const int equipmentLeft = blockLeft(side, EQUIPMENT_LEFT, EQUIPMENT_WIDTH);
		createArtifacts(side, Point(equipmentLeft - EQUIPMENT_SOURCE_X - 65, BODY_TOP - EQUIPMENT_SOURCE_Y - 8));

		const bool foreign = hero->tempOwner != GAME->interface()->cb->getPlayerID();
		auto backpack = std::make_shared<CButton>(Point(blockLeft(side, 4, 52), SKILL_BUTTONS_TOP),
			AnimationPath::builtin("heroBackpack"), CButton::tooltipLocalized("vcmi.heroWindow.openBackpack"),
			[this, side](){ backpackShortcut(side == 0); });
		backpack->setOverlay(std::make_shared<CPicture>(ImagePath::builtin("heroWindow/backpackButtonIcon")));
		backpack->block(foreign);
		transferControls.push_back(backpack);
		questlogButton[side] = std::make_shared<CButton>(Point(blockLeft(side, 62, 52), SKILL_BUTTONS_TOP + 2),
			AnimationPath::builtin("hsbtns4.def"), CButton::tooltip(LIBRARY->generaltexth->translate("core.heroscrn.0")),
			std::bind(&CExchangeWindow::questLogShortcut, this));
		questlogButton[side]->block(!GAME->interface()->hasJournalEntries());
	}

	const int armyLeft = blockLeft(0, 0, ARMY_WIDTH);
	const int armyRight = blockLeft(1, 0, ARMY_WIDTH);
	garr = std::make_shared<CGarrisonInt>(Point(armyLeft, ARMY_TOP), ARMY_SLOT_PITCH - ARMY_SLOT_WIDTH,
		Point(armyRight - armyLeft, 0), heroInst[0], heroInst[1], true, false);
	const auto split = CButton::tooltip(LIBRARY->generaltexth->translate("core.tcommand.3"));
	for(int side : {0, 1})
	{
		// Beside the army, on the leather towards the centre column.
		const int x = side == 0 ? armyLeft + ARMY_WIDTH + 9 : armyRight - 9 - 48;
		garr->addSplitBtn(std::make_shared<CButton>(Point(x, ARMY_TOP + 16), AnimationPath::builtin("TSBTNS.DEF"),
			split, [this](){ garr->splitClick(); }, EShortcut::HERO_ARMY_SPLIT));
	}

	createTransferColumn();
	createQuitButton(Point(CENTER_LEFT + (CENTER_WIDTH - 64) / 2, ARMY_TOP + 17), queryID);
	statusbar = CGStatusBar::create(std::make_shared<CPicture>(background->getSurface(),
		Rect(1, STATUS_TOP + 1, WIDTH - 2, HEIGHT - STATUS_TOP - 2), 1, STATUS_TOP + 1));
}

void CExchangeWindow::createTransferColumn()
{
	using namespace exchangeLayout;
	// Each group: a caption, the swap button, then move-all-left and move-all-right.
	// Every button calls the same controller as the original quick-exchange layout.
	const bool leftForeign = heroInst[0]->tempOwner != GAME->interface()->cb->getPlayerID();
	const bool rightForeign = heroInst[1]->tempOwner != GAME->interface()->cb->getPlayerID();
	const int center = CENTER_LEFT + CENTER_WIDTH / 2;
	const auto button = [this](Point position, const char * image, const std::string & hover, const std::string & help,
		std::function<void()> callback, bool blocked)
	{
		auto result = std::make_shared<CButton>(position, AnimationPath::builtin(image), CButton::tooltip(hover, help), callback);
		result->block(blocked);
		transferControls.push_back(result);
	};
	const auto caption = [this, center](int y, const std::string & text)
	{
		transferControls.push_back(std::make_shared<CLabel>(center, y, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, text, CENTER_WIDTH - 12));
	};
	const int swapX = center - TRANSFER_BUTTON_WIDTH / 2;
	const int leftX = center - TRANSFER_BUTTON_WIDTH - 2;
	const int rightX = center + 2;

	caption(28, "Swap all");
	button(Point(swapX, 40), "NH_exchangeSwap", "Swap all", "Swap the two heroes' armies and all their artifacts.",
		[this]()
		{
			controller.swapArmy();
			controller.swapArtifacts(true, true);
		}, leftForeign || rightForeign);

	struct Group
	{
		const char * name;
		const char * what;
		std::function<void()> swap;
		std::function<void(bool)> move;
	};
	const std::array<Group, 4> groups = {{
		{"Army", "troops", [this](){ controller.swapArmy(); }, [this](bool leftToRight){ moveUnitsShortcut(leftToRight); }},
		{"Equipped", "equipped artifacts", [this](){ controller.swapArtifacts(true, false); },
			[this](bool leftToRight){ controller.moveArtifacts(leftToRight, true, false); }},
		{"All artifacts", "artifacts, equipped and in the backpack", [this](){ controller.swapArtifacts(true, true); },
			[this](bool leftToRight){ controller.moveArtifacts(leftToRight, true, true); }},
		{"Backpack", "backpacks", [this](){ controller.swapArtifacts(false, true); },
			[this](bool leftToRight){ controller.moveArtifacts(leftToRight, false, true); }},
	}};
	for(size_t index = 0; index < groups.size(); ++index)
	{
		const auto & group = groups[index];
		const int top = 92 + static_cast<int>(index) * 112;
		caption(top, group.name);
		button(Point(swapX, top + 12), "NH_exchangeSwap", std::string("Swap ") + group.what,
			std::string("Swap the two heroes' ") + group.what + ".", group.swap, leftForeign || rightForeign);
		button(Point(leftX, top + 46), "NH_exchangeLeft", std::string("Move ") + group.what + " left",
			std::string("Move the right hero's ") + group.what + " to the left hero.", [move = group.move](){ move(false); }, rightForeign);
		button(Point(rightX, top + 46), "NH_exchangeRight", std::string("Move ") + group.what + " right",
			std::string("Move the left hero's ") + group.what + " to the right hero.", [move = group.move](){ move(true); }, leftForeign);
	}
}
