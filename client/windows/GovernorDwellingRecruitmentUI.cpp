/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectUI.h"
#include "CCastleInterface.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../render/Colors.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/texts/MetaString.h"

namespace
{
const CGTownInstance * currentTown(ObjectInstanceID townId)
{
	const auto * interface = GAME->interface();
	if(!interface || !interface->makingTurn || !interface->castleInt || interface->castleInt->town->id != townId)
		return nullptr;
	const auto * town = interface->cb->getTown(townId);
	return town && town->getOwner().isValidPlayer() && town->getOwner() == interface->playerID ? town : nullptr;
}

const CGDwelling * liveSource(ObjectInstanceID townId, ObjectInstanceID sourceId)
{
	const auto * town = currentTown(townId);
	if(!town)
		return nullptr;
	const auto * source = dynamic_cast<const CGDwelling *>(GAME->interface()->cb->getObj(sourceId, false));
	return source && source->getOwner() == GAME->interface()->playerID
		&& townRecruitmentOffers::canRecruitAtGoverningTown(*source, *town) ? source : nullptr;
}

std::vector<const CGDwelling *> eligibleSources(const CGTownInstance & town)
{
	std::vector<const CGDwelling *> sources;
	if(!currentTown(town.id))
		return sources;
	for(const auto * object : GAME->interface()->cb->getMyObjects())
		if(const auto * source = dynamic_cast<const CGDwelling *>(object);
			source && source->getOwner() == GAME->interface()->playerID
			&& townRecruitmentOffers::canRecruitAtGoverningTown(*source, town))
			sources.push_back(source);
	std::ranges::sort(sources, {}, &CGDwelling::id);
	return sources;
}

void openRecruitment(ObjectInstanceID townId, ObjectInstanceID sourceId)
{
	const auto * source = liveSource(townId, sourceId);
	const auto * town = currentTown(townId);
	if(!source || !town)
		return;
	auto recruit = [townId, sourceId](CreatureID creature, int count)
	{
		const auto * liveDwelling = liveSource(townId, sourceId);
		const auto * liveTown = currentTown(townId);
		if(!liveDwelling || !liveTown || count <= 0)
			return;
		GAME->interface()->cb->recruitCreatures(liveDwelling, liveTown->getUpperArmy(), creature, count, -1, townId);
	};
	ENGINE->windows().createAndPushWindow<CRecruitmentWindow>(source, -1, town->getUpperArmy(), recruit, nullptr, -87);
}
}

namespace governorProjectUI
{
std::shared_ptr<CButton> createDwellingRecruitmentButton(ObjectInstanceID town)
{
	auto button = std::make_shared<CButton>(Point(24, 345), AnimationPath::builtin("settingsWindow/button190"),
		CButton::tooltip("Recruit from Dwellings", "Recruit from owned Development III dwellings registered to this town, using their shared stock at normal prices."),
		[town] { showDwellingRecruitment(town); });
	button->setTextOverlay("Recruit from Dwellings", FONT_SMALL, Colors::YELLOW);
	return button;
}

bool hasRecruitableDwellings(const CGTownInstance & town)
{
	if(!currentTown(town.id))
		return false;
	const auto objects = GAME->interface()->cb->getMyObjects();
	return std::ranges::any_of(objects, [&town](const auto * object)
	{
		const auto * source = dynamic_cast<const CGDwelling *>(object);
		return source && source->getOwner() == GAME->interface()->playerID
			&& townRecruitmentOffers::canRecruitAtGoverningTown(*source, town);
	});
}

void showDwellingRecruitment(ObjectInstanceID townId)
{
	const auto * town = currentTown(townId);
	if(!town)
		return;
	const auto sources = eligibleSources(*town);
	if(sources.empty())
		return;
	std::vector<ObjectInstanceID> ids;
	std::vector<std::string> labels;
	for(const auto * source : sources)
	{
		ids.push_back(source->id);
		labels.push_back(source->getObjectName().toString(&GAME->translator()));
	}
	auto select = [townId, ids](int index)
	{
		if(index >= 0 && static_cast<size_t>(index) < ids.size())
			openRecruitment(townId, ids[index]);
	};
	auto window = std::make_shared<CObjectListWindow>(labels, nullptr, "Recruit from Dwellings", "Shared stock; normal prices.", select);
	window->onPopup = [townId, ids](int index)
	{
		if(index < 0 || static_cast<size_t>(index) >= ids.size())
			return;
		if(const auto * source = liveSource(townId, ids[index]))
			CRClickPopup::createAndPush(holdingDetails(*source)
				+ "\nRecruit here into this town's upper army. These troops use the dwelling's actual stock at normal prices.");
	};
	ENGINE->windows().pushWindow(window);
}
}
