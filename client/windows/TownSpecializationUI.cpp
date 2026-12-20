/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownDevelopmentUI.h"

#include "CCastleInterface.h"
#include "CMessage.h"
#include "CWindowObject.h"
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
#include "../widgets/TextControls.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownSpecialization.h"

namespace
{
std::string specializationText(const char * id)
{
	return GAME->translator().translate(id);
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
			specializationText("new-horizons.town.rename"));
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

ArtifactID townMachineIconArtifact(const CGTownInstance & town, ArtifactID baseArtifact)
{
	const auto * target = baseArtifact.hasValue() ? baseArtifact.toArtifact() : nullptr;
	if(!target || target->getWarMachine() == CreatureID::NONE)
		return baseArtifact;
	for(const auto & offer : town.getWarMachineShopOffers())
		if(const auto * entity = offer.artifact.toArtifact(); entity && entity->getWarMachine() == target->getWarMachine())
			return offer.artifact;
	return baseArtifact;
}

std::shared_ptr<CComponent> specializationIcon(const CGTownInstance & town, const newHorizonsTowns::Specialization & specialty)
{
	switch(specialty.effect)
	{
	case newHorizonsTowns::SpecializationEffect::RESOURCES:
		if(specialty.dailyResource > 0)
			return std::make_shared<CComponent>(ComponentType::RESOURCE_PER_DAY, specialty.resource,
				specialty.dailyResource, CComponent::medium);
		if(specialty.weeklyResource > 0)
			return std::make_shared<CComponent>(ComponentType::RESOURCE, specialty.resource,
				specialty.weeklyResource, CComponent::medium);
		return {};
	case newHorizonsTowns::SpecializationEffect::CREATURE_GROWTH:
		return std::make_shared<CComponent>(ComponentType::CREATURE, specialty.creature,
			specialty.weeklyGrowth, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::GOVERNOR_EXPERIENCE:
		return std::make_shared<CComponent>(ComponentType::EXPERIENCE, ComponentSubType(),
			specialty.governorExperience, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::WEEKLY_VISIT_EXPERIENCE:
		return std::make_shared<CComponent>(ComponentType::EXPERIENCE, ComponentSubType(),
			specialty.weeklyVisitExperience, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::MACHINE_PRICE:
	{
		const ArtifactID iconArt = specialty.machineDisplayArtifact.hasValue()
			? specialty.machineDisplayArtifact : townMachineIconArtifact(town, specialty.machineArtifact);
		return std::make_shared<CComponent>(ComponentType::ARTIFACT, iconArt, std::nullopt, CComponent::medium);
	}
	case newHorizonsTowns::SpecializationEffect::MARKETPLACE_COUNT:
		return std::make_shared<CComponent>(ComponentType::BUILDING,
			BuildingTypeUniqueID(town.getFactionID(), BuildingID::MARKETPLACE), std::nullopt, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::HERO_HIRE_DISCOUNT:
	case newHorizonsTowns::SpecializationEffect::THIEVES_GUILD_COUNT:
		return std::make_shared<CComponent>(ComponentType::BUILDING,
			BuildingTypeUniqueID(town.getFactionID(), BuildingID::TAVERN), std::nullopt, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::CONSTRUCTION_DISCOUNT:
		return std::make_shared<CComponent>(ComponentType::BUILDING,
			BuildingTypeUniqueID(town.getFactionID(), BuildingID::TOWN_HALL), std::nullopt, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::RECRUIT_DISCOUNT:
		return std::make_shared<CComponent>(ComponentType::RESOURCE, GameResID(GameResID::GOLD), std::nullopt, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::VISIT_MOVEMENT:
		return std::make_shared<CComponent>(ComponentType::SEC_SKILL, SecondarySkill(SecondarySkill::LOGISTICS),
			1, CComponent::medium);
	case newHorizonsTowns::SpecializationEffect::NONE:
		return {};
	}
	return {};
}

class TownSpecializationWindow final : public CWindowObject
{
	ObjectInstanceID townId;
	std::shared_ptr<CFilledTexture> texture;
	std::shared_ptr<CLabel> heading;
	std::shared_ptr<CTextBox> name;
	std::shared_ptr<CTextBox> effect;
	std::shared_ptr<CTextBox> lore;
	std::shared_ptr<CComponent> icon;
	std::shared_ptr<CButton> rename;
	std::shared_ptr<CButton> back;

	void openRename()
	{
		const auto * town = GAME->interface()->cb->getTown(townId);
		if(!town || town->getOwner() != GAME->interface()->playerID)
			return;
		close();
		ENGINE->windows().createAndPushWindow<TownRenameWindow>(*town);
	}

	void addButtons(bool owned)
	{
		if(owned)
		{
			rename = std::make_shared<CButton>(Point(14, pos.h - 40), AnimationPath::builtin("settingsWindow/button80"),
				CButton::tooltip(specializationText("new-horizons.town.rename.hover")), [this] { openRename(); });
			rename->setTextOverlay(specializationText("new-horizons.town.rename.action"), FONT_SMALL, Colors::YELLOW);
		}
		back = std::make_shared<CButton>(Point(pos.w - 78, pos.h - 40), AnimationPath::builtin("IOKAY.DEF"),
			CButton::tooltip(), [this] { close(); }, EShortcut::GLOBAL_ACCEPT);
	}

	void layoutContent(const CGTownInstance & town, int maximumHeight, int footer)
	{
		const auto specialty = newHorizonsTowns::specialization(town);
		if(specialty)
		{
			icon = specializationIcon(town, *specialty);
			if(icon)
			{
				icon->clearLines();
				icon->setInputEnabled(false);
			}
		}

		const int iconW = (icon && icon->image) ? icon->image->pos.w : 0;
		const bool wideIcon = iconW > 64;
		const int textX = (icon && !wideIcon) ? (14 + iconW + 14) : 14;
		const int textWidth = pos.w - textX - 14;
		heading = std::make_shared<CLabel>(textX, 12, FONT_TINY, ETextAlignment::TOPLEFT, Colors::YELLOW,
			specializationText("new-horizons.town.specialization.title"), textWidth);
		const auto title = specialty ? specialty->name : GAME->translator().translate(town.getNameTextID());
		const int maximumNameHeight = std::min(60, (maximumHeight - footer - 32) / 3);
		const int nameHeight = std::min(maximumNameHeight, CMessage::guessHeight(title, textWidth, FONT_MEDIUM));
		name = std::make_shared<CTextBox>(title, Rect(textX, 28, textWidth, nameHeight), 0,
			FONT_MEDIUM, ETextAlignment::TOPLEFT, Colors::YELLOW);

		int contentY = 32 + nameHeight;
		int wideIconY = contentY;
		if(wideIcon)
		{
			wideIconY = contentY + 2;
			contentY = wideIconY + icon->image->pos.h + 8;
		}

		const auto description = specialty ? specialty->description() : specializationText("new-horizons.town.specialization.none");
		const std::string loreText = specialty ? specialty->lore : std::string();
		const int availableTextHeight = std::max(42, maximumHeight - footer - contentY);
		const int rawEffectHeight = std::max(28, CMessage::guessHeight(description, textWidth, FONT_SMALL));
		const int rawLoreHeight = loreText.empty() ? 0 : CMessage::guessHeight(loreText, textWidth, FONT_SMALL);
		const int loreGap = loreText.empty() ? 0 : 10;
		const int effectHeight = loreText.empty()
			? std::min(availableTextHeight, std::max(42, rawEffectHeight))
			: std::min(rawEffectHeight, std::max(28, availableTextHeight - loreGap - std::min(rawLoreHeight, availableTextHeight / 2)));
		effect = std::make_shared<CTextBox>(description, Rect(textX, contentY, textWidth, effectHeight), 0,
			FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
		int bottomY = contentY + effectHeight;
		if(!loreText.empty())
		{
			const int remaining = std::max(20, maximumHeight - footer - bottomY - loreGap);
			const int loreHeight = std::min(remaining, rawLoreHeight);
			lore = std::make_shared<CTextBox>(loreText, Rect(textX, bottomY + loreGap, textWidth, loreHeight), 0,
				FONT_SMALL, ETextAlignment::TOPLEFT, ColorRGBA(220, 198, 138));
			bottomY += loreGap + loreHeight;
		}
		pos.h = std::max(bottomY + footer, (!wideIcon && icon && icon->image) ? (icon->image->pos.h + 36 + footer) : 0);
		if(icon && icon->image)
		{
			// CComponent::init can shift icon->pos left of icon->image->pos for centered subtitles;
			// anchor by the actual image rectangle so the portrait never overlaps the text column.
			const Point imageOffset = icon->image->pos.topLeft() - icon->pos.topLeft();
			const Point targetImageTopLeft = wideIcon
				? pos.topLeft() + Point((pos.w - icon->image->pos.w) / 2, wideIconY)
				: pos.topLeft() + Point(14, 28 + (pos.h - footer - 28 - icon->image->pos.h) / 2);
			icon->moveTo(targetImageTopLeft - imageOffset);
		}
	}

public:
	TownSpecializationWindow(const CGTownInstance & town, const Rect & anchor, bool transient)
		: CWindowObject(BORDERED | (transient ? RCLICK_POPUP : 0)), townId(town.id)
	{
		OBJECT_CONSTRUCTION;
		const auto * castle = GAME->interface()->castleInt;
		auto bounds = castle ? castle->pos : Rect(Point(), ENGINE->screenDimensions());
		if(bounds.w < 200 || bounds.h < 200)
			bounds = Rect(Point(), ENGINE->screenDimensions());
		constexpr int frameMargin = 16;
		pos.w = std::min(396, std::max(180, bounds.w - 2 * frameMargin));
		const int maximumHeight = std::min(transient ? 360 : 420, bounds.h - 2 * frameMargin);
		const int footer = transient ? 14 : 58;
		layoutContent(town, maximumHeight, footer);

		texture = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, pos.w, pos.h));
		moveChildForeground(heading.get());
		moveChildForeground(name.get());
		moveChildForeground(effect.get());
		if(lore)
			moveChildForeground(lore.get());
		if(icon)
			moveChildForeground(icon.get());
		if(transient)
		{
			const int x = std::clamp(anchor.x, bounds.x + frameMargin,
				std::max(bounds.x + frameMargin, bounds.x + bounds.w - pos.w - frameMargin));
			const int y = std::clamp(anchor.y - pos.h - 20, bounds.y + frameMargin,
				std::max(bounds.y + frameMargin, bounds.y + bounds.h - pos.h - frameMargin));
			moveTo(Point(x, y));
		}
		else
		{
			addUsedEvents(KEYBOARD);
			addButtons(town.getOwner() == GAME->interface()->playerID);
			center();
		}
		updateShadow();
	}

	void keyPressed(EShortcut key) override
	{
		if(key == EShortcut::GLOBAL_CANCEL)
			close();
	}
};
}

namespace townDevelopmentUI
{
void inspectSpecialization(const CGTownInstance & town)
{
	ENGINE->windows().createAndPushWindow<TownSpecializationWindow>(town, Rect(), false);
}

void openRenameDialog(const CGTownInstance & town)
{
	if(town.getOwner() == GAME->interface()->playerID)
		ENGINE->windows().createAndPushWindow<TownRenameWindow>(town);
}

void showSpecializationPopup(const CGTownInstance & town, const Rect & anchor)
{
	ENGINE->windows().createAndPushWindow<TownSpecializationWindow>(town, anchor, true);
}
}
