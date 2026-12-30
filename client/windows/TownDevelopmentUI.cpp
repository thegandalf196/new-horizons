/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownDevelopmentUI.h"

#include "CCastleInterface.h"
#include "CMessage.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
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
std::string townDevelopmentText(const char * id)
{
	return GAME->translator().translate(id);
}

std::string numberText(const char * id, int64_t value)
{
	auto message = MetaString::createFromTextID(id);
	message.replaceNumber(value);
	return message.toString(&GAME->translator());
}

class TownLevelHelp final : public CIntObject
{
	const CGTownInstance & town;
	std::shared_ptr<CFilledTexture> texture;

	void draw(Canvas & to)
	{
		if(!isActive() || !isHovered() || !pos.isInside(ENGINE->getCursorPosition()))
			return;

		const auto level = numberText("new-horizons.town.level.help", newHorizonsTowns::developmentLevel(town));
		const auto explanation = townDevelopmentText("new-horizons.town.level.explanation");
		std::string experience;
		if(town.getOwner() == GAME->interface()->playerID && newHorizonsGovernors::enabled(*town.cb))
			if(const auto * governor = newHorizonsEstates::townSteward(town))
			{
				const auto quote = newHorizonsGovernors::serviceExperienceBreakdown(town, *governor);
				experience = numberText("new-horizons.governors.experience.daily",
					newHorizonsGovernors::isServing(town) ? quote.total : 0);
			}

		const auto * castle = GAME->interface()->castleInt;
		const auto bounds = castle ? castle->pos : Rect(Point(), ENGINE->screenDimensions());
		const int maximumWidth = std::clamp(bounds.w - 20, 32, 340);
		auto lines = CMessage::breakText(level, maximumWidth - 14, FONT_SMALL);
		const size_t headingLines = lines.size();
		for(const auto & message : {explanation, experience})
		{
			const auto wrapped = CMessage::breakText(message, maximumWidth - 14, FONT_SMALL);
			lines.insert(lines.end(), wrapped.begin(), wrapped.end());
		}

		const auto & font = ENGINE->renderHandler().loadFont(FONT_SMALL);
		const int lineHeight = static_cast<int>(font->getLineHeight()) + 2;
		int width = 0;
		for(const auto & line : lines)
			width = std::max(width, static_cast<int>(font->getStringWidth(line)));
		width += 14;
		const int height = lineHeight * static_cast<int>(lines.size()) + 10;
		const int left = bounds.x + 10;
		const int x = std::clamp(pos.x, left, std::max(left, bounds.x + bounds.w - width - 10));
		const int y = std::max(bounds.y + 10, pos.y - height - 4);
		texture->pos = Rect(x, y, width, height);
		texture->showAll(to);
		to.drawBorder(texture->pos, Colors::METALLIC_GOLD);
		for(size_t i = 0; i < lines.size(); ++i)
			to.drawText(texture->pos.topLeft() + Point(7, 5 + static_cast<int>(i) * lineHeight),
				FONT_SMALL, i < headingLines ? Colors::YELLOW : Colors::WHITE, ETextAlignment::TOPLEFT, lines[i]);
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
	std::string currentSpecialty;
	int currentLevel = -1;

	bool refresh()
	{
		const auto translatedName = GAME->translator().translate(town.getNameTextID());
		const int townLevel = newHorizonsTowns::developmentLevel(town);
		const auto specialty = newHorizonsTowns::specialization(town);
		const std::string specialtyName = specialty ? specialty->name : std::string();
		if(translatedName == currentName && townLevel == currentLevel && specialtyName == currentSpecialty)
			return false;
		currentName = translatedName;
		currentSpecialty = specialtyName;
		currentLevel = townLevel;

		// Town Levels belong to the Governors package and are hidden with Governors off.
		const bool showLevel = town.cb->areGovernorsEnabled();
		level->setEnabled(showLevel);
		levelHelp->setEnabled(showLevel);
		level->setText(numberText("new-horizons.town.level.short", currentLevel));
		const int levelWidth = showLevel ? static_cast<int>(level->getWidth()) : 0;
		name->setMaxWidth(std::max(1, pos.w - levelWidth - 10));
		name->setText(currentName);
		const int nameWidth = static_cast<int>(name->getWidth());
		level->moveTo(pos.topLeft() + Point(nameWidth + 6, 2));
		nameAction->pos = Rect(pos.topLeft(), Point(nameWidth, pos.h));
		nameHover->pos = nameAction->pos;
		levelHelp->pos = level->pos;

		const bool owned = town.getOwner() == GAME->interface()->playerID;
		const bool hasSpecializations = !newHorizonsEstates::townDevelopmentPackageOff(*town.cb);
		if(hasSpecializations)
		{
			const auto message = owned
				? "new-horizons.town.specialization.hoverOwned" : "new-horizons.town.specialization.hover";
			nameHover->hoverText = specialtyName.empty()
				? townDevelopmentText(message) : (specialtyName + " — " + townDevelopmentText(message));
		}
		else
		{
			nameHover->hoverText = owned ? townDevelopmentText("new-horizons.town.rename.hover") : "";
		}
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
		nameAction = std::make_shared<LRClickableArea>(Rect(),
			[this]
			{
				if(!newHorizonsEstates::townDevelopmentPackageOff(*this->town.cb))
					townDevelopmentUI::inspectSpecialization(this->town);
				else
					townDevelopmentUI::openRenameDialog(this->town);
			},
			[this]
			{
				if(!newHorizonsEstates::townDevelopmentPackageOff(*this->town.cb))
					townDevelopmentUI::showSpecializationPopup(this->town, nameAction->pos);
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
