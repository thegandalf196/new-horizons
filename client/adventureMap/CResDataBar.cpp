/*
 * CResDataBar.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CResDataBar.h"

#include "../CPlayerInterface.h"
#include "render/Canvas.h"
#include "render/CAnimation.h"
#include "render/Colors.h"
#include "render/IImage.h"
#include "render/IRenderHandler.h"
#include "../render/IFont.h"
#include "render/EFont.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/TextAlignment.h"
#include "../widgets/CComponent.h"
#include "../windows/InfoWindows.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/TextOperations.h"
#include "../../lib/ResourceSet.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/networkPacks/Component.h"

namespace
{
constexpr int adventureResourceWidth = 90;
constexpr int adventureResourceGap = 4;
constexpr int nativeDateSourceLeft = 600;
constexpr int nativeDateWidth = 194;
constexpr int adventureSidebarWidth = 199;
constexpr int adventureOuterInset = 3;

std::pair<EFonts, EFonts> resourceRowFonts(const std::string & stock, const std::string & gain, int width, int height)
{
	const std::array<std::pair<EFonts, EFonts>, 7> choices = {{{FONT_BIG, FONT_MEDIUM},
		{FONT_BIG, FONT_SMALL}, {FONT_MEDIUM, FONT_MEDIUM}, {FONT_MEDIUM, FONT_SMALL},
		{FONT_SMALL, FONT_SMALL}, {FONT_SMALL, FONT_TINY}, {FONT_TINY, FONT_TINY}}};
	for(const auto & [stockFont, gainFont] : choices)
	{
		const auto & a = ENGINE->renderHandler().loadFont(stockFont);
		const auto & b = ENGINE->renderHandler().loadFont(gainFont);
		if(a->getStringWidth(stock) <= width && b->getStringWidth(gain) <= width
			&& a->getLineHeight() + b->getLineHeight() + 2 <= height - 6)
			return {stockFont, gainFont};
	}
	return {FONT_TINY, FONT_TINY};
}

std::string resourceValue(int64_t value, bool signedValue, int width)
{
	const std::string prefix = signedValue && value >= 0 ? "+" : "";
	const auto exact = prefix + std::to_string(value);
	if(ENGINE->renderHandler().loadFont(FONT_TINY)->getStringWidth(exact) <= width)
		return exact;
	// The existing income popup always retains the exact unabridged values.
	return prefix + TextOperations::formatMetric(value, 3);
}

void resourceCell(Canvas & to, const std::shared_ptr<IImage> & texture, const Rect & area)
{
	for(int y = 0; y < area.h; y += 13)
		for(int x = 0; x < area.w; x += 41)
			to.draw(texture, area.topLeft() + Point(x, y),
				Rect(38, 4, std::min(41, area.w - x), std::min(13, area.h - y)));
	to.drawColorBlended(area, ColorRGBA(0, 0, 0, 80));
	to.drawBorder(area, ColorRGBA(168, 141, 68));
	to.drawLine(area.topLeft() + Point(1, 1), area.topLeft() + Point(area.w - 2, 1),
		ColorRGBA(242, 218, 121), ColorRGBA(168, 141, 68));
	to.drawLine(area.topLeft() + Point(1, area.h - 2), area.topLeft() + Point(area.w - 2, area.h - 2),
		ColorRGBA(52, 32, 21), ColorRGBA(52, 32, 21));
}
}

CResDataBar::CResDataBar(const ImagePath & imageName, const Point & position)
{
	addUsedEvents(SHOW_POPUP);

	pos.x += position.x;
	pos.y += position.y;

	background = ENGINE->renderHandler().loadImage(imageName, EImageBlitMode::OPAQUE);
	background->playerColored(GAME->interface()->playerID);

	pos.w = background->width();
	pos.h = background->height();
}

CResDataBar::CResDataBar(const ImagePath & defname, int x, int y, int offx, int offy, int resdist, int datedist):
	CResDataBar(defname, Point(x,y))
{
	for (int i = 0; i < 7 ; i++)
		resourcePositions[GameResID(i)] = Point( offx + resdist*i, offy );

	datePosition = resourcePositions[EGameResID::GOLD] + Point(datedist, 0);
}

int CResDataBar::adventureWidth(int availableWidth)
{
	const int width = std::max(0, std::min(availableWidth - adventureOuterInset,
		7 * adventureResourceWidth + 6 * adventureResourceGap));
	if(width <= 6 * adventureResourceGap)
		return width;
	const int cellWidth = (width - 6 * adventureResourceGap) / 7;
	return 7 * cellWidth + 6 * adventureResourceGap;
}

int CResDataBar::adventureMapAreaWidth(int footerWidth)
{
	return std::max(0, footerWidth - adventureSidebarWidth + adventureOuterInset);
}

int CResDataBar::adventureLeftOffset(int footerWidth, int reserve)
{
	const int mapWidth = adventureMapAreaWidth(footerWidth);
	return std::max(reserve, (mapWidth - adventureWidth(mapWidth - reserve)) / 2);
}

void CResDataBar::setAdventureLayout(const Point & size, int reserve)
{
	adventureLayout = true;
	adventureDateArea = Rect(pos.x + size.x - nativeDateWidth, pos.y + size.y - background->height(),
		nativeDateWidth, background->height());
	pos.w = adventureWidth(adventureMapAreaWidth(size.x) - reserve);
	pos.x += adventureLeftOffset(size.x, reserve);
	pos.h = size.y;
	resourceIcons = ENGINE->renderHandler().loadAnimation(AnimationPath::builtin("RESOURCE"), EImageBlitMode::COLORKEY);
	for(size_t frame = 0; frame < resourceIcons->size(); ++frame)
		if(const auto icon = resourceIcons->getImage(frame))
			icon->scaleTo(Point(24, 24), EScalingAlgorithm::NEAREST);
}

int CResDataBar::resourceSectionWidth() const
{
	if(resourcePositions.empty())
		return 0;
	const int count = resourcePositions.size();
	return count * ((pos.w - (count - 1) * adventureResourceGap) / count) + (count - 1) * adventureResourceGap;
}

void CResDataBar::drawAdventure(Canvas & to, const ResourceSet & income)
{
	to.drawColor(pos, ColorRGBA(45, 25, 18));
	const int count = resourcePositions.size();
	const int cellWidth = count ? (resourceSectionWidth() - (count - 1) * adventureResourceGap) / count : 0;
	int left = pos.x;
	for(const auto & [resource, unused] : resourcePositions)
	{
		const Rect cell(left, pos.y, cellWidth, pos.h);
		resourceCell(to, background, cell);
		CanvasClipRectGuard clip(to, Rect(left + 3, pos.y + 3, cellWidth - 6, pos.h - 6));
		const auto icon = resourceIcons->getImage(resource.getNum());
		if(icon)
			to.draw(icon, Point(left + cellWidth / 4 - icon->width() / 2, pos.y + (pos.h - icon->height()) / 2));
		const int textWidth = cellWidth / 2 - 5;
		const auto amount = resourceValue(GAME->interface()->cb->getResourceAmount(resource), false, textWidth);
		const auto gain = income[resource];
		const auto gainText = resourceValue(gain, true, textWidth);
		const auto [stockFont, gainFont] = resourceRowFonts(amount, gainText, textWidth, pos.h);
		const int stockHeight = ENGINE->renderHandler().loadFont(stockFont)->getLineHeight();
		const int gainHeight = ENGINE->renderHandler().loadFont(gainFont)->getLineHeight();
		const int textTop = pos.y + (pos.h - stockHeight - gainHeight - 2) / 2;
		const int textLeft = left + cellWidth / 2;
		to.drawText(Point(textLeft, textTop), stockFont, ColorRGBA(245, 232, 197), ETextAlignment::TOPLEFT, amount);
		to.drawText(Point(textLeft, textTop + stockHeight + 2), gainFont,
			gain < 0 ? Colors::RED : ColorRGBA(128, 255, 128), ETextAlignment::TOPLEFT, gainText);
		left += cellWidth + adventureResourceGap;
	}
	drawAdventureDate(to);
}

void CResDataBar::drawAdventureDate(Canvas & to)
{
	if(!datePosition)
		return;
	to.draw(background, adventureDateArea.topLeft(),
		Rect(nativeDateSourceLeft, 0, nativeDateWidth, background->height()));
	to.drawText(adventureDateArea.topLeft() + *datePosition - Point(nativeDateSourceLeft, 0),
		FONT_SMALL, Colors::WHITE, ETextAlignment::TOPLEFT, buildDateString());
}

void CResDataBar::setAdditionalAdventureLayout(int height)
{
	additionalAdventureResource = true;
	setHeight(height);
}

void CResDataBar::setHeight(int height)
{
	pos.h = std::max(height, background->height());
}

void CResDataBar::drawBackground(Canvas & to) const
{
	const int extraHeight = pos.h - background->height();
	if(extraHeight == 0)
	{
		to.draw(background, pos.topLeft());
		return;
	}

	// AResBar's icons occupy rows 2..19. Keep them intact, and extend the
	// recess with a two-dimensional, icon-free native texture patch.
	constexpr int bodyTop = 20;
	constexpr int borderHeight = 2;
	constexpr int textureX = 38;
	constexpr int textureY = 4;
	constexpr int textureWidth = 41;
	constexpr int textureHeight = 13;
	const int bodyBottom = pos.h - borderHeight;
	to.draw(background, pos.topLeft(), Rect(0, 0, pos.w, bodyTop));
	for(int y = bodyTop; y < bodyBottom; y += textureHeight)
		for(int x = 0; x < pos.w; x += textureWidth)
			to.draw(background, pos.topLeft() + Point(x, y), Rect(textureX, textureY,
				std::min(textureWidth, pos.w - x), std::min(textureHeight, bodyBottom - y)));

	// Continue the native vertical cell bevels, rather than stretching icon
	// pixels or repeating the diagonally shaded bottom edge of each recess.
	for(int y = bodyTop; y < bodyBottom; y += textureHeight)
	{
		const int height = std::min(textureHeight, bodyBottom - y);
		for(int cell = 0; cell < std::min(7, pos.w / 84); ++cell)
		{
			const int left = cell * 84;
			to.draw(background, pos.topLeft() + Point(left, y), Rect(left, textureY, 5, height));
			to.draw(background, pos.topLeft() + Point(left + 80, y), Rect(left + 80, textureY, 4, height));
		}
		// Gold's recess is wider; its native separator also frames the date.
		if(pos.w == 794)
			to.draw(background, pos.topLeft() + Point(592, y), Rect(592, textureY, 20, height));
		to.draw(background, pos.topLeft() + Point(pos.w - 7, y), Rect(pos.w - 7, textureY, 7, height));
	}
	to.draw(background, pos.topLeft() + Point(0, bodyBottom),
		Rect(0, background->height() - borderHeight, pos.w, borderHeight));
}

void CResDataBar::setDatePosition(const Point & position)
{
	datePosition = position;
}

void CResDataBar::setResourcePosition(const GameResID & resource, const Point & position)
{
	resourcePositions[resource] = position;
}

std::string CResDataBar::buildDateString()
{
	auto calendar = GAME->interface()->cb->getCalendar();

	MetaString date;
	date.appendTextID("vcmi.adventureMap.dateFormat");
	date.replaceTokenTextID("%MONTH", "core.genrltxt.62");
	date.replaceTokenNumber("%MONTHNUMBER", calendar.getMonth());
	date.replaceTokenTextID("%WEEK", "core.genrltxt.63");
	date.replaceTokenNumber("%WEEKNUMBER", calendar.getWeek());
	date.replaceTokenTextID("%DAY", "core.genrltxt.64");
	date.replaceTokenNumber("%DAYNUMBER", calendar.getDayOfWeek());

	return date.toString(&GAME->translator());
}

void CResDataBar::show(Canvas & to)
{
	showAll(to);
}

void CResDataBar::drawAdditionalAdventureResources(Canvas & to, const ResourceSet & income)
{
	const auto callback = GAME->interface()->cb;
	for(const auto & [resource, anchor] : resourcePositions)
	{
		const auto amount = std::to_string(callback->getResourceAmount(resource));
		const auto gain = income[resource];
		const auto gainText = (gain >= 0 ? "+" : "") + std::to_string(gain);
		const auto [stockFont, gainFont] = resourceRowFonts(amount, gainText, pos.w - anchor.x - 4, pos.h);
		const int stockHeight = ENGINE->renderHandler().loadFont(stockFont)->getLineHeight();
		const int gainHeight = ENGINE->renderHandler().loadFont(gainFont)->getLineHeight();
		const int textTop = (pos.h - stockHeight - gainHeight - 2) / 2;
		to.drawText(pos.topLeft() + Point(anchor.x, textTop),
			stockFont, Colors::WHITE, ETextAlignment::TOPLEFT, amount);
		to.drawText(pos.topLeft() + Point(anchor.x, textTop + stockHeight + 2), gainFont,
			gain < 0 ? Colors::RED : ColorRGBA(128, 255, 128), ETextAlignment::TOPLEFT, gainText);
	}
}

void CResDataBar::showAll(Canvas & to)
{
	const auto callback = GAME->interface()->cb;
	if(adventureLayout || additionalAdventureResource)
	{
		const auto * player = callback->getPlayerState(GAME->interface()->playerID);
		const auto income = player ? player->dailyResourceIncome() : ResourceSet();
		if(adventureLayout)
			drawAdventure(to, income);
		else
		{
			drawBackground(to);
			drawAdditionalAdventureResources(to, income);
		}
		return;
	}

	drawBackground(to);
	for(const auto & [resource, anchor] : resourcePositions)
		to.drawText(pos.topLeft() + anchor, FONT_SMALL, Colors::WHITE, ETextAlignment::TOPLEFT,
			std::to_string(callback->getResourceAmount(resource)));

	if(datePosition)
		to.drawText(pos.topLeft() + *datePosition,
			FONT_SMALL, Colors::WHITE, ETextAlignment::TOPLEFT, buildDateString());
}

void CResDataBar::setPlayerColor(PlayerColor player)
{
	background->playerColored(player);
}

void CResDataBar::showPopupWindow(const Point & cursorPosition)
{
	if((cursorPosition.x - pos.x) > (adventureLayout ? resourceSectionWidth() : 600))
		return;

	const auto * playerState = GAME->interface()->cb->getPlayerState(GAME->interface()->playerID);
	const auto income = playerState->dailyResourceIncome();

	std::vector<std::shared_ptr<CComponent>> comp;
	for (auto & i : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		std::string text = std::to_string(GAME->interface()->cb->getResourceAmount(i));
		if(income[i])
			text += "\n{" + std::string(income[i] < 0 ? "red|" : "lightgreen|+")
				+ std::to_string(income[i]) + "}";
		comp.push_back(std::make_shared<CComponent>(ComponentType::RESOURCE, i, text));
	}

	std::string popupText = LIBRARY->generaltexth->translate("core.genrltxt.270");

	CRClickPopup::createAndPush(popupText, comp);
}
