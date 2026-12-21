/*
 * AssetGeneratorExchange.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "AssetGenerator.h"
#include "AssetGeneratorPanels.h"

#include "../GameEngine.h"
#include "../windows/ExchangeWindowLayout.h"
#include "render/CanvasImage.h"
#include "IRenderHandler.h"


namespace
{
/// Rect of a block placed at `x` (left-hero panel coordinates), mirrored for the right hero.
Rect exchangePanelBlock(int side, int x, int y, int w, int h)
{
	using namespace exchangeLayout;
	return Rect(blockLeft(side, x, w), y, w, h);
}

void drawExchangeHeroPanel(Canvas & canvas, int side, bool leadership, const std::shared_ptr<IImage> & equipment)
{
	using namespace exchangeLayout;
	// Header: name block, then four primary columns.
	assetGeneratorPanels::drawRecessed(canvas, exchangePanelBlock(side, 0, HEADER_TOP, NAME_BLOCK_WIDTH, HEADER_HEIGHT), false);
	for(int column = 0; column < 4; ++column)
	{
		const Rect block = exchangePanelBlock(side, PRIMARY_LEFT, HEADER_TOP, 4 * PRIMARY_WIDTH, HEADER_HEIGHT);
		assetGeneratorPanels::drawRecessed(canvas, Rect(block.x + column * PRIMARY_WIDTH, HEADER_TOP, PRIMARY_WIDTH, HEADER_HEIGHT), false);
	}

	// Specialty, Experience, Morale and Luck.
	assetGeneratorPanels::drawRecessed(canvas, exchangePanelBlock(side, 0, LINE2_TOP, SPECIALTY_WIDTH, LINE_HEIGHT), false);
	assetGeneratorPanels::drawRecessed(canvas, exchangePanelBlock(side, EXPERIENCE_LEFT, LINE2_TOP, EXPERIENCE_WIDTH, LINE_HEIGHT), false);
	const Rect cells = exchangePanelBlock(side, CELL_LEFT, LINE2_TOP, 2 * CELL_WIDTH, LINE_HEIGHT);
	for(int cell = 0; cell < 2; ++cell)
	{
		assetGeneratorPanels::drawRecessed(canvas, Rect(cells.x + cell * CELL_WIDTH, LINE2_TOP, CELL_WIDTH, LINE_HEIGHT), false);
		assetGeneratorPanels::drawRecessed(canvas, Rect(cells.x + cell * CELL_WIDTH, STAT_TOP, CELL_WIDTH, STAT_HEIGHT), false);
	}

	// The hero window's stat row, with its cell dividers.
	const Rect row = exchangePanelBlock(side, 0, STAT_TOP, heroStatRow::WIDTH, STAT_HEIGHT);
	assetGeneratorPanels::drawRecessed(canvas, row, true);
	for(std::size_t cell = 1; cell < heroStatRow::COUNT; ++cell)
	{
		const int x = row.x + heroStatRow::cells(leadership)[cell].x - heroStatRow::LEFT;
		if(x <= row.x)
			continue; // The first visible cell starts at the row edge.
		canvas.drawLine(Point(x, STAT_TOP + 2), Point(x, STAT_TOP + STAT_HEIGHT - 3), assetGeneratorPanels::SHADE, assetGeneratorPanels::SHADE);
		canvas.drawLine(Point(x + 1, STAT_TOP + 2), Point(x + 1, STAT_TOP + STAT_HEIGHT - 3), assetGeneratorPanels::EDGE, assetGeneratorPanels::EDGE);
	}

	// Skills with three perk slots each, then the backpack and quest log buttons.
	const Rect skills = exchangePanelBlock(side, 0, BODY_TOP, SKILLS_WIDTH, EQUIPMENT_HEIGHT);
	assetGeneratorPanels::drawRecessed(canvas, skills, true);
	for(int skill = 0; skill < SKILL_ROWS; ++skill)
	{
		const int y = SKILL_ROW_TOP + skill * SKILL_ROW_HEIGHT;
		assetGeneratorPanels::drawRecessed(canvas, Rect(skills.x + 2, y, SKILL_NAME_WIDTH - 2, SKILL_ROW_HEIGHT - 2), false);
		for(int ability = 0; ability < 3; ++ability)
			assetGeneratorPanels::drawSlot(canvas, Rect(skills.x + SKILL_NAME_WIDTH + 2 + ability * (PERK_SLOT_WIDTH + 2), y + 2, PERK_SLOT_WIDTH, PERK_SLOT_WIDTH), false);
	}

	// The native equipment panel, unscaled; artifacts are drawn by the window.
	const Rect equipmentBlock = exchangePanelBlock(side, EQUIPMENT_LEFT, BODY_TOP, EQUIPMENT_WIDTH, EQUIPMENT_HEIGHT);
	canvas.draw(equipment, equipmentBlock.topLeft(), Rect(EQUIPMENT_SOURCE_X, EQUIPMENT_SOURCE_Y, EQUIPMENT_WIDTH, EQUIPMENT_HEIGHT));
	assetGeneratorPanels::drawRecessed(canvas, equipmentBlock, true);
}

void drawExchangeArmyRow(Canvas & canvas, int side, const std::shared_ptr<IImage> & blue)
{
	using namespace exchangeLayout;
	// Exactly the hero's seven slots; the split button sits on the leather beside them.
	const Rect army = exchangePanelBlock(side, 0, ARMY_TOP, ARMY_WIDTH, ARMY_HEIGHT);
	assetGeneratorPanels::drawAnchoredTexture(canvas, blue, army);
	for(int slot = 0; slot < ARMY_SLOTS; ++slot)
		assetGeneratorPanels::drawSlot(canvas, Rect(army.x + slot * ARMY_SLOT_PITCH, ARMY_TOP, ARMY_SLOT_WIDTH, ARMY_HEIGHT), true);
	assetGeneratorPanels::drawRecessed(canvas, Rect(army.x - 2, ARMY_TOP - 2, army.w + 4, army.h + 4), true);
}

/// Rows of the 14x14..28x14 transfer glyph: an arrow pointing right, left, or both ways.
bool insideExchangeArrow(int x, int y, int width, int height, int arrows)
{
	using namespace exchangeLayout;
	const double dy = std::abs(y + 0.5 - height / 2.0);
	const double halfHead = height / 2.0;
	const int head = arrows == 2 ? 10 : 13;
	const bool leftHead = arrows == 2 || arrows == -1;
	const bool rightHead = arrows == 2 || arrows == 1;
	if(rightHead && x >= width - head)
		return dy <= halfHead * (width - 0.5 - x) / head;
	if(leftHead && x < head)
		return dy <= halfHead * (x + 0.5) / head;
	return dy <= 2.0; // the shaft is four pixels thick
}
}

AssetGenerator::CanvasPtr AssetGenerator::createNewHorizonsExchangeBackground(bool leadership) const
{
	using namespace exchangeLayout;
	auto image = createDialogBackground(Point(WIDTH, HEIGHT));
	Canvas canvas = image->getCanvas();
	auto blue = ENGINE->renderHandler().loadImage(ImageLocator(ImagePath::builtin("DialogBoxBackground_blue"), EImageBlitMode::OPAQUE));
	auto equipment = ENGINE->renderHandler().loadImage(ImageLocator(ImagePath::builtin("HeroScr3"), EImageBlitMode::OPAQUE));
	equipment->playerColored(PlayerColor(1));
	for(int side : {0, 1})
	{
		drawExchangeHeroPanel(canvas, side, leadership, equipment);
		drawExchangeArmyRow(canvas, side, blue);
	}
	assetGeneratorPanels::drawRecessed(canvas, Rect(CENTER_LEFT + 4, HEADER_TOP, CENTER_WIDTH - 8, ARMY_TOP - HEADER_TOP - 6), true);
	canvas.drawBorder(Rect(0, STATUS_TOP, WIDTH, HEIGHT - STATUS_TOP), assetGeneratorPanels::EDGE);
	return image;
}

AssetGenerator::AnimationLayoutMap AssetGenerator::createExchangeTransferButton(int arrows)
{
	using namespace exchangeLayout;
	// Same leather and bevels as the backpack button family, with the glyph
	// drawn inside: 10px clear on the left and right, 8px above and below.
	AnimationLayoutMap layout;
	const std::array<std::string, 4> states = {"normal", "pressed", "blocked", "highlighted"};
	const std::string kind = arrows == 2 ? "Swap" : arrows == 1 ? "Right" : "Left";
	for(size_t state = 0; state < states.size(); ++state)
	{
		const auto spriteName = ImagePath::builtin("NH_exchange" + kind + "_" + states[state] + ".png");
		imageFiles[spriteName] = [this, state, arrows]()
		{
			constexpr int width = TRANSFER_BUTTON_WIDTH;
			constexpr int height = TRANSFER_BUTTON_HEIGHT;
			constexpr int glyphWidth = 28;
			constexpr int glyphHeight = 14;
			const bool pressed = state == 1;
			const bool blocked = state == 2;
			const bool highlighted = state == 3;
			auto image = createDialogBackground(Point(width, height));
			Canvas canvas = image->getCanvas();
			const auto line = [&canvas](int x, int y, int w, int h, const ColorRGBA & color)
			{
				canvas.drawColorBlended(Rect(x, y, w, h), color);
			};
			if(pressed)
			{
				line(3, 3, width - 6, height - 6, ColorRGBA(0, 0, 0, 96));
				canvas.drawBorder(Rect(0, 0, width, height), ColorRGBA(0, 0, 0, 255));
				line(1, 1, 1, height - 2, ColorRGBA(255, 255, 255, 48));
				line(1, 1, width - 2, 1, ColorRGBA(255, 255, 255, 96));
				line(2, 2, 1, height - 4, ColorRGBA(255, 255, 255, 64));
				line(2, 2, width - 4, 1, ColorRGBA(255, 255, 255, 128));
			}
			else
			{
				line(2, 2, width - 4, height - 4, ColorRGBA(0, 0, 0, 80));
				line(0, 0, 1, height, ColorRGBA(255, 255, 255, 64));
				line(0, 0, width, 1, ColorRGBA(255, 255, 255, 128));
				line(1, 1, 1, height - 2, ColorRGBA(255, 255, 255, 80));
				line(1, 1, width - 2, 1, ColorRGBA(255, 255, 255, 160));
				line(1, height - 2, width - 2, 1, ColorRGBA(0, 0, 0, 192));
				line(width - 2, 1, 1, height - 2, ColorRGBA(0, 0, 0, 192));
				line(0, height - 1, width, 1, ColorRGBA(0, 0, 0, 255));
				line(width - 1, 0, 1, height, ColorRGBA(0, 0, 0, 255));
			}

			const ColorRGBA outline = blocked ? ColorRGBA(48, 44, 40) : ColorRGBA(40, 26, 10);
			const ColorRGBA lightFill = blocked ? ColorRGBA(150, 142, 128) : highlighted ? ColorRGBA(255, 240, 176) : ColorRGBA(239, 214, 140);
			const ColorRGBA darkFill = blocked ? ColorRGBA(112, 106, 96) : highlighted ? ColorRGBA(231, 198, 112) : ColorRGBA(198, 156, 74);
			const Point origin((width - glyphWidth) / 2 + (pressed ? 1 : 0), (height - glyphHeight) / 2 + (pressed ? 1 : 0));
			for(int y = -1; y <= glyphHeight; ++y)
			{
				for(int x = -1; x <= glyphWidth; ++x)
				{
					const auto inside = [&](int px, int py)
					{
						return px >= 0 && py >= 0 && px < glyphWidth && py < glyphHeight && insideExchangeArrow(px, py, glyphWidth, glyphHeight, arrows);
					};
					if(inside(x, y))
						canvas.drawColor(Rect(origin.x + x, origin.y + y, 1, 1), y < glyphHeight / 2 ? lightFill : darkFill);
					else if(inside(x - 1, y) || inside(x + 1, y) || inside(x, y - 1) || inside(x, y + 1))
						canvas.drawColor(Rect(origin.x + x, origin.y + y, 1, 1), outline);
				}
			}
			return image;
		};
		layout[0].push_back(ImageLocator(spriteName, EImageBlitMode::SIMPLE));
	}
	return layout;
}
