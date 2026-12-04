/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownDevelopmentUI.h"

#include "InfoWindows.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/CComponent.h"
#include "../widgets/CTextInput.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "render/Canvas.h"
#include "render/IFont.h"
#include "render/IRenderHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorExperience.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/TownDevelopment.h"
#include "../../lib/mapObjects/TownSpecialization.h"
#include "../../lib/texts/MetaString.h"

#include <boost/algorithm/string/join.hpp>

namespace
{
std::string text(const char * id)
{
	return GAME->translator().translate(id);
}

std::string numberText(const char * id, int64_t value)
{
	auto message = MetaString::createFromTextID(id);
	message.replaceNumber(value);
	return message.toString(&GAME->translator());
}

void showSpecialization(const CGTownInstance & town)
{
	const auto specialty = newHorizonsTowns::specialization(town);
	if(!specialty)
	{
		GAME->interface()->showInfoDialog(CInfoWindow::genText(text("new-horizons.town.specialization.title"),
			text("new-horizons.town.specialization.none")));
		return;
	}

	std::shared_ptr<CComponent> icon;
	if(specialty->dailyResource > 0)
		icon = std::make_shared<CComponent>(ComponentType::RESOURCE_PER_DAY, specialty->resource, specialty->dailyResource);
	else if(specialty->weeklyGrowth > 0)
		icon = std::make_shared<CComponent>(ComponentType::CREATURE, specialty->creature, specialty->weeklyGrowth);
	else if(specialty->governorExperience > 0)
		icon = std::make_shared<CComponent>(ComponentType::EXPERIENCE, ComponentSubType(), specialty->governorExperience);

	const auto description = specialty->description();
	CInfoWindow::TCompsInfo components;
	if(icon)
	{
		icon->customDescription = description;
		components.push_back(icon);
	}
	GAME->interface()->showInfoDialog(CInfoWindow::genText(specialty->name, description), components);
}

class TownRenameWindow final : public CWindowObject
{
	ObjectInstanceID townId;
	std::shared_ptr<CFilledTexture> texture;
	std::shared_ptr<CLabel> heading;
	std::shared_ptr<TransparentFilledRectangle> inputFrame;
	std::shared_ptr<CTextInput> input;
	std::shared_ptr<CButton> confirmButton;
	std::shared_ptr<CButton> cancelButton;

	void confirm()
	{
		const auto * town = GAME->interface()->cb->getTown(townId);
		auto name = input->getText();
		if(town && town->getOwner() == GAME->interface()->playerID
			&& !name.empty() && name != GAME->translator().translate(town->getNameTextID()))
			GAME->interface()->cb->setTownName(town, name);
		close();
	}

public:
	explicit TownRenameWindow(const CGTownInstance & town)
		: CWindowObject(BORDERED), townId(town.id)
	{
		OBJECT_CONSTRUCTION;
		pos.w = 250;
		pos.h = 112;
		center();
		updateShadow();

		texture = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, pos.w, pos.h));
		heading = std::make_shared<CLabel>(125, 19, FONT_MEDIUM, ETextAlignment::CENTER, Colors::YELLOW,
			text("new-horizons.town.rename"));
		inputFrame = std::make_shared<TransparentFilledRectangle>(Rect(16, 36, 218, 24),
			ColorRGBA(0, 0, 0, 85), Colors::METALLIC_GOLD);
		input = std::make_shared<CTextInput>(Rect(20, 39, 210, 18), FONT_MEDIUM, ETextAlignment::CENTER, true);
		input->setText(GAME->translator().translate(town.getNameTextID()));
		confirmButton = std::make_shared<CButton>(Point(44, 73), AnimationPath::builtin("IOKAY.DEF"),
			CButton::tooltip(), [this] { confirm(); }, EShortcut::GLOBAL_ACCEPT);
		cancelButton = std::make_shared<CButton>(Point(142, 73), AnimationPath::builtin("ICANCEL.DEF"),
			CButton::tooltip(), [this] { close(); }, EShortcut::GLOBAL_CANCEL);
	}
};

class TownLevelHelp final : public CIntObject
{
	const CGTownInstance & town;
	std::shared_ptr<CFilledTexture> texture;

	void draw(Canvas & to)
	{
		if(!isActive() || !isHovered() || !pos.isInside(ENGINE->getCursorPosition()))
			return;

		const auto level = numberText("new-horizons.town.level.help", newHorizonsTowns::developmentLevel(town));
		const auto explanation = text("new-horizons.town.level.explanation");
		std::string experience;
		if(town.getOwner() == GAME->interface()->playerID && newHorizonsGovernors::enabled(*town.cb))
			if(const auto * governor = newHorizonsEstates::townSteward(town))
			{
				const auto quote = newHorizonsGovernors::serviceExperienceBreakdown(town, *governor);
				experience = numberText("new-horizons.governors.experience.daily",
					newHorizonsGovernors::isServing(town) ? quote.total : 0);
			}

		const auto & font = ENGINE->renderHandler().loadFont(FONT_SMALL);
		const int lineHeight = static_cast<int>(font->getLineHeight()) + 2;
		const int width = static_cast<int>(std::max({font->getStringWidth(level), font->getStringWidth(explanation),
			font->getStringWidth(experience)})) + 14;
		const int height = lineHeight * (experience.empty() ? 2 : 3) + 10;
		texture->pos = Rect(pos.x, pos.y - height - 3, width, height);
		texture->showAll(to);
		to.drawBorder(texture->pos, Colors::METALLIC_GOLD);
		const Point firstLine = texture->pos.topLeft() + Point(7, 5);
		to.drawText(firstLine, FONT_SMALL, Colors::YELLOW, ETextAlignment::TOPLEFT, level);
		to.drawText(firstLine + Point(0, lineHeight), FONT_SMALL, Colors::WHITE, ETextAlignment::TOPLEFT, explanation);
		if(!experience.empty())
			to.drawText(firstLine + Point(0, 2 * lineHeight), FONT_SMALL, Colors::WHITE, ETextAlignment::TOPLEFT, experience);
	}

public:
	explicit TownLevelHelp(const CGTownInstance & town) : CIntObject(HOVER), town(town)
	{
		OBJECT_CONSTRUCTION;
		setRedrawParent(true);
		texture = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect());
	}

	void hover(bool) override { redraw(); }
	void show(Canvas & to) override { draw(to); }
	void showAll(Canvas & to) override { draw(to); }
};

class TownTitle final : public CIntObject
{
	const CGTownInstance & town;
	std::shared_ptr<CLabel> name;
	std::shared_ptr<CLabel> level;
	std::shared_ptr<CHoverableArea> nameHover;
	std::shared_ptr<LRClickableArea> nameAction;
	std::shared_ptr<TownLevelHelp> levelHelp;
	std::string currentName;
	int currentLevel = -1;

	bool refresh()
	{
		const auto translatedName = GAME->translator().translate(town.getNameTextID());
		const int townLevel = newHorizonsTowns::developmentLevel(town);
		if(translatedName == currentName && townLevel == currentLevel)
			return false;
		currentName = translatedName;
		currentLevel = townLevel;

		level->setText(numberText("new-horizons.town.level.short", currentLevel));
		const int levelWidth = static_cast<int>(level->getWidth());
		name->setMaxWidth(std::max(1, pos.w - levelWidth - 5));
		name->setText(currentName);
		const int nameWidth = static_cast<int>(name->getWidth());
		level->moveTo(pos.topLeft() + Point(nameWidth + 5, 1));
		nameAction->pos = Rect(pos.topLeft(), Point(nameWidth, pos.h));
		nameHover->pos = nameAction->pos;
		levelHelp->pos = Rect(level->pos.topLeft(), Point(levelWidth, pos.h - 1));

		const auto message = town.getOwner() == GAME->interface()->playerID
			? "new-horizons.town.specialization.hoverOwned" : "new-horizons.town.specialization.hover";
		nameHover->hoverText = text(message);
		return true;
	}

public:
	TownTitle(const CGTownInstance & town, const Rect & area) : town(town)
	{
		OBJECT_CONSTRUCTION;
		pos = area + pos.topLeft();
		setRedrawParent(true);

		name = std::make_shared<CLabel>(0, 0, FONT_MEDIUM, ETextAlignment::TOPLEFT, Colors::WHITE);
		level = std::make_shared<CLabel>(0, 1, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW);
		name->setAutoRedraw(false);
		level->setAutoRedraw(false);
		nameHover = std::make_shared<CHoverableArea>();
		nameAction = std::make_shared<LRClickableArea>(Rect(), [this] { showSpecialization(this->town); }, [this] {
			if(this->town.getOwner() == GAME->interface()->playerID)
				ENGINE->windows().createAndPushWindow<TownRenameWindow>(this->town);
		});
		levelHelp = std::make_shared<TownLevelHelp>(town);
		refresh();
	}

	void show(Canvas & to) override
	{
		if(refresh())
			redraw();
		CIntObject::show(to);
	}

	void showAll(Canvas & to) override
	{
		refresh();
		CIntObject::showAll(to);
	}
};
}

namespace townDevelopmentUI
{
std::shared_ptr<CIntObject> createTitle(const CGTownInstance & town, const Rect & area)
{
	return std::make_shared<TownTitle>(town, area);
}

std::string governorExperienceText(const CGTownInstance & town, const CGHeroInstance & hero)
{
	const auto quote = newHorizonsGovernors::serviceExperienceBreakdown(town, hero);
	const bool earnsExperience = newHorizonsGovernors::isServing(town);
	std::string result = numberText("new-horizons.governors.experience.daily", earnsExperience ? quote.total : 0);
	if(!earnsExperience)
		result += " " + numberText("new-horizons.governors.experience.eligible", quote.total);

	std::vector<std::string> parts;
	if(quote.base || quote.usesTownDevelopment)
		parts.push_back(numberText("new-horizons.governors.experience.base", quote.base));
	if(quote.usesTownDevelopment)
		parts.push_back(numberText("new-horizons.governors.experience.development", quote.development));
	if(quote.specialization)
		parts.push_back(numberText("new-horizons.governors.experience.specialization", quote.specialization));
	if(quote.learning)
		parts.push_back(numberText("new-horizons.governors.experience.learning", quote.learning));
	if(!parts.empty())
		result += "\n" + boost::algorithm::join(parts, " + ");
	return result;
}
}
