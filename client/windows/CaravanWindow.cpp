/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CaravanWindow.h"
#include "GUIClasses.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"

#include "../../lib/CCreatureHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/networkPacks/PacksForClient.h"

#include <limits>

namespace
{
const CCallback & callback()
{
	return *GAME->interface()->cb;
}

bool ownedDwelling(const CGDwelling * dwelling, PlayerColor owner)
{
	return caravans::isExternalDwelling(dwelling) && dwelling->getOwner() == owner;
}
}

CaravanWindow::CaravanWindow(ObjectInstanceID openedFrom)
	: CWindowObject(BORDERED)
	, owner(GAME->interface()->playerID)
	, dwellingDestination(openedFrom)
	, originTown(openedFrom)
	, townDestination(ObjectInstanceID::NONE)
{
	pos.w = 670;
	pos.h = 468;
	center();
	updateShadow();

	OBJECT_CONSTRUCTION;
	chrome.push_back(std::make_shared<CFilledTexture>(ImagePath::builtin("DIBOXBCK"), Rect(0, 0, pos.w, pos.h)));
	chrome.push_back(std::make_shared<CLabel>(335, 18, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, "Caravans"));
	chrome.push_back(std::make_shared<TransparentFilledRectangle>(Rect(19, 110, 632, 298),
		ColorRGBA(0, 0, 0, 77), Colors::METALLIC_GOLD));

	const std::array<std::string, 3> names = {"Dwellings", "Towns", "In Transit"};
	for(size_t index = 0; index < tabs.size(); ++index)
	{
		tabs[index] = std::make_shared<CButton>(Point(30 + static_cast<int>(index) * 210, 36),
			AnimationPath::builtin("settingsWindow/button190"), CButton::tooltip(names[index]),
			[this, index]() { changeTab(static_cast<Tab>(index)); });
		tabs[index]->setTextOverlay(names[index], FONT_SMALL, Colors::YELLOW);
	}
	chrome.push_back(std::make_shared<CButton>(Point(579, 422), AnimationPath::builtin("ICN6432"),
		CButton::tooltip("Close"), [this]() { close(); }, EShortcut::GLOBAL_CANCEL));
	refresh();
}

void CaravanWindow::activate()
{
	CWindowObject::activate();
	scheduleRefresh();
}

void CaravanWindow::scheduleRefresh()
{
	if(refreshScheduled)
		return;
	refreshScheduled = true;
	ENGINE->dispatchMainThread([window = weak_from_this()]()
	{
		if(const auto self = window.lock())
		{
			self->refreshScheduled = false;
			if(GAME->interface() && GAME->interface()->playerID == self->owner
				&& ENGINE->windows().isTopWindow(self.get()))
				self->refresh();
		}
	});
}

void CaravanWindow::changeTab(Tab next)
{
	if(tab == next)
		return;
	tab = next;
	if(!pendingRequest)
		requestStatus.clear();
	scheduleRefresh();
}

void CaravanWindow::refresh()
{
	const auto validDestination = [this](ObjectInstanceID id)
	{
		return callback().isCaravanDestination(town(id));
	};
	if(!validDestination(dwellingDestination))
	{
		const auto options = towns(false, ObjectInstanceID::NONE);
		dwellingDestination = options.empty() ? ObjectInstanceID::NONE : options.front()->id;
	}
	if(!town(originTown) || town(originTown)->getOwner() != owner)
	{
		const auto options = towns(true, ObjectInstanceID::NONE);
		originTown = options.empty() ? ObjectInstanceID::NONE : options.front()->id;
		townOrders.clear();
	}
	if(townDestination == originTown || !validDestination(townDestination))
	{
		const auto options = towns(false, originTown);
		townDestination = options.empty() ? ObjectInstanceID::NONE : options.front()->id;
	}

	for(size_t index = 0; index < tabs.size(); ++index)
		tabs[index]->setBorderColor(index == static_cast<size_t>(tab)
			? std::make_optional(Colors::BRIGHT_YELLOW) : std::nullopt);

	content.clear();
	OBJECT_CONSTRUCTION;
	switch(tab)
	{
	case Tab::Dwellings:
		refreshDwellingChoices();
		drawDwellings();
		break;
	case Tab::Towns:
	{
		const auto * origin = town(originTown);
		townRoute = origin ? routeDays(origin->visitablePos(), town(townDestination)) : std::nullopt;
		drawTownTransfer();
		break;
	}
	case Tab::Transit:
		drawTransit();
		break;
	}
	ENGINE->windows().totalRedraw();
}

void CaravanWindow::label(Point at, const std::string & text, int maxWidth, bool heading, bool centred)
{
	content.push_back(std::make_shared<CLabel>(at.x, at.y, FONT_SMALL,
		centred ? ETextAlignment::CENTER : ETextAlignment::TOPLEFT,
		heading ? Colors::YELLOW : Colors::WHITE, text, maxWidth));
}

void CaravanWindow::button(Point at, const std::string & size, const std::string & text,
	const std::function<void()> & action, bool enabled, bool selected)
{
	auto control = std::make_shared<CButton>(at, AnimationPath::builtin("settingsWindow/button" + size),
		CButton::tooltip(), action);
	{
		OBJECT_CONSTRUCTION_TARGETED(control.get());
		control->setOverlay(std::make_shared<CLabel>(control->pos.w / 2, control->pos.h / 2, FONT_SMALL,
			ETextAlignment::CENTER, enabled ? Colors::YELLOW : Colors::WHITE, text, control->pos.w - 12));
	}
	if(selected)
		control->setBorderColor(Colors::BRIGHT_YELLOW);
	control->block(!enabled);
	content.push_back(std::move(control));
}

void CaravanWindow::portrait(Point at, CreatureID creature, bool small, bool selected)
{
	const auto * type = creature.hasValue() ? creature.toCreature() : nullptr;
	const Point dimensions = small ? Point(32, 32) : Point(58, 64);
	content.push_back(std::make_shared<TransparentFilledRectangle>(Rect(at - Point(1, 1), dimensions + Point(2, 2)),
		ColorRGBA(0, 0, 0, 115), selected ? Colors::BRIGHT_YELLOW : Colors::METALLIC_GOLD));
	if(type)
		content.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin(small ? "CPRSMALL" : "TWCRPORT"),
			type->getIconIndex(), 0, at.x, at.y));
}

void CaravanWindow::pageControls(int current, int maximum, const std::function<void(int)> & turnPage)
{
	if(maximum <= 0)
		return;
	button(Point(26, 365), "32", "<", [turnPage]() { turnPage(-1); }, current > 0);
	label(Point(89, 381), std::to_string(current + 1) + " / " + std::to_string(maximum + 1), 56, false, true);
	button(Point(120, 365), "32", ">", [turnPage]() { turnPage(1); }, current < maximum);
}

const CGTownInstance * CaravanWindow::town(ObjectInstanceID id) const
{
	return id.hasValue() ? callback().getTown(id) : nullptr;
}

std::vector<const CGTownInstance *> CaravanWindow::towns(bool onlyOwned, ObjectInstanceID excluded) const
{
	auto result = callback().getTownsInfo(onlyOwned);
	std::erase_if(result, [excluded](const auto * item)
	{
		return item->id == excluded || !callback().isCaravanDestination(item);
	});
	std::ranges::sort(result, {}, [](const auto * item) { return item->id; });
	return result;
}

std::vector<const caravans::Caravan *> CaravanWindow::journeys() const
{
	return callback().getActiveCaravans();
}

std::optional<int> CaravanWindow::routeDays(const int3 & from, const CGTownInstance * to) const
{
	const auto estimate = callback().estimateCaravanTravel(from, to);
	return estimate ? std::optional<int>(estimate->days) : std::nullopt;
}

void CaravanWindow::refreshDwellingChoices()
{
	dwellingChoices.clear();
	const auto * destination = town(dwellingDestination);
	for(const auto * object : callback().getMyObjects())
	{
		const auto * dwelling = dynamic_cast<const CGDwelling *>(object);
		if(!ownedDwelling(dwelling, owner))
			continue;
		const auto days = routeDays(dwelling->visitablePos(), destination);
		const auto name = dwelling->getObjectName().toString(&GAME->translator());
		for(size_t row = 0; row < dwelling->creatures.size(); ++row)
		{
			const auto offer = townRecruitmentOffers::query(*dwelling, row, owner);
			if(!offer)
				continue;
			const auto count = static_cast<int>(std::min(offer->available,
				static_cast<uint32_t>(std::numeric_limits<int>::max())));
			for(const auto creature : offer->choices)
			{
				const auto * type = creature.hasValue() ? creature.toCreature() : nullptr;
				if(type && type->warMachine == ArtifactID::NONE)
					dwellingChoices.push_back({{dwelling->id, static_cast<int32_t>(offer->row), creature, 0}, count, name, days});
			}
		}
	}
	std::ranges::sort(dwellingChoices, {}, [](const DwellingChoice & item)
	{
		return DwellingChoiceKey{item.order.dwelling, item.order.row, item.order.creature};
	});
	const auto removed = std::erase_if(dwellingOrders, [this](const auto & selection)
	{
		return std::ranges::none_of(dwellingChoices, [&selection](const auto & choice)
		{
			return selection.first == DwellingChoiceKey{choice.order.dwelling, choice.order.row, choice.order.creature};
		});
	});
	if(removed && requestStatus.empty())
		requestStatus = "A selected dwelling is no longer available.";
}

CaravanWindow::Costs CaravanWindow::dwellingCost(bool & affordable) const
{
	const auto resources = callback().getResourceAmount();
	Costs total(resources.size());
	affordable = true;
	std::map<std::pair<ObjectInstanceID, int32_t>, int64_t> rowTotals;
	for(const auto & [key, order] : dwellingOrders)
	{
		const auto * dwelling = dynamic_cast<const CGDwelling *>(callback().getObj(order.dwelling, false));
		const auto choice = std::ranges::find_if(dwellingChoices, [&order](const DwellingChoice & item)
		{
			return item.order.dwelling == order.dwelling && item.order.row == order.row
				&& item.order.creature == order.creature;
		});
		if(!ownedDwelling(dwelling, owner) || choice == dwellingChoices.end())
		{
			affordable = false;
			continue;
		}
		const int64_t rowTotal = (rowTotals[{order.dwelling, order.row}] += order.count);
		affordable &= choice->days.has_value() && rowTotal <= choice->available;
		const auto cost = dwelling->getTotalRecruitmentCost(order.creature, 1);
		total.resize(std::max(total.size(), cost.size()));
		for(size_t index = 0; index < cost.size(); ++index)
		{
			// The treasury can never represent a price beyond this threshold.
			const int64_t unaffordable = int64_t{std::numeric_limits<TResource>::max()} + 1;
			total[index] = std::min(unaffordable, total[index] + int64_t{cost[index]} * order.count);
		}
	}
	for(size_t index = 0; index < total.size(); ++index)
		affordable &= total[index] >= 0 && total[index] <= resources[index];
	return total;
}

std::string CaravanWindow::costText(const Costs & costs)
{
	std::string text;
	for(size_t index = 0; index < costs.size(); ++index)
	{
		if(costs[index] == 0)
			continue;
		const auto * resource = GameResID(static_cast<int32_t>(index)).toResource();
		if(!resource)
			continue;
		if(!text.empty())
			text += ", ";
		text += std::to_string(costs[index]) + " " + resource->getNameTranslated();
	}
	return text.empty() ? "Free" : text;
}

std::string CaravanWindow::townName(const CGTownInstance * value)
{
	return value ? GAME->translator().translate(value->getNameTextID()) : "No town";
}

std::string CaravanWindow::travelTime(int days)
{
	if(days < 0)
		return "Arrival unknown";
	if(days == 0)
		return "At destination";
	return std::to_string(days) + (days == 1 ? " day" : " days");
}

std::string CaravanWindow::statusText(caravans::Status status)
{
	switch(status)
	{
	case caravans::Status::Travelling: return "Travelling";
	case caravans::Status::Blocked: return "Blocked";
	case caravans::Status::AwaitingRedirection: return "Awaiting redirection";
	case caravans::Status::AwaitingGarrisonSpace: return "Awaiting garrison space";
	}
	return {};
}

bool CaravanWindow::canIssue() const
{
	const auto * interface = GAME->interface();
	return interface && interface->playerID == owner && interface->makingTurn
		&& interface->cb->caravansEnabled() && !pendingRequest;
}

void CaravanWindow::chooseTown(const std::string & title, bool onlyOwned, ObjectInstanceID excluded,
	const std::function<void(CaravanWindow &, ObjectInstanceID)> & finished)
{
	std::vector<std::string> labels;
	std::vector<ObjectInstanceID> ids;
	for(const auto * option : towns(onlyOwned, excluded))
	{
		labels.push_back(townName(option));
		ids.push_back(option->id);
	}
	if(ids.empty())
		return;
	auto choose = [window = weak_from_this(), ids = std::move(ids), finished](int index)
	{
		if(const auto self = window.lock(); self && index >= 0 && static_cast<size_t>(index) < ids.size())
		{
			finished(*self, ids[index]);
			self->scheduleRefresh();
		}
	};
	ENGINE->windows().createAndPushWindow<CObjectListWindow>(labels, nullptr, title, "", std::move(choose));
}

void CaravanWindow::setPending(int request, caravans::Action action)
{
	if(request < 0)
		requestStatus = "The caravan order could not be submitted.";
	else
	{
		pendingRequest = Pending{static_cast<uint32_t>(request), action};
		requestStatus = "Sending caravan order…";
	}
	scheduleRefresh();
}

void CaravanWindow::requestApplied(uint32_t request, bool result)
{
	if(!pendingRequest || pendingRequest->id != request)
		return;
	const auto action = pendingRequest->action;
	pendingRequest.reset();
	if(result)
	{
		if(action != caravans::Action::Redirect)
		{
			if(action == caravans::Action::Recruit)
				dwellingOrders.clear();
			else
				townOrders.clear();
			tab = Tab::Transit;
			transitPage = 0;
			selectedJourney.reset();
		}
		requestStatus.clear();
	}
	else
		requestStatus = "The caravan order was declined. Review your selection and route.";
	scheduleRefresh();
}

void CaravanWindow::stateChanged(PlayerColor player)
{
	if(!ENGINE)
		return;
	for(const auto & window : ENGINE->windows().findWindows<CaravanWindow>())
		if(window->owner == player)
			window->scheduleRefresh();
}

void CaravanWindow::mapStateChanged()
{
	if(ENGINE)
		if(const auto window = ENGINE->windows().topWindow<CaravanWindow>())
			window->scheduleRefresh();
}

void CaravanWindow::requestRealized(PlayerColor player, const PackageApplied & request)
{
	if(!ENGINE)
		return;
	for(const auto & window : ENGINE->windows().findWindows<CaravanWindow>())
		if(window->owner == player)
			window->requestApplied(request.requestID, request.result);
}
