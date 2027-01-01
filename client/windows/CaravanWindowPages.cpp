/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CaravanWindow.h"
#include "CSplitWindow.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"

#include "../../lib/CCreatureHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"

namespace
{
constexpr int dwellingPageSize = 5;
constexpr int transitPageSize = 5;

int lastPage(size_t entries, int pageSize)
{
	return entries == 0 ? 0 : static_cast<int>((entries - 1) / pageSize);
}

std::string creatureName(CreatureID creature)
{
	const auto * type = creature.toCreature();
	return type ? GAME->translator().translate(type->getNamePluralTextID()) : std::string{};
}
}

void CaravanWindow::drawDwellings()
{
	label(Point(31, 84), "Destination", 92, true);
	button(Point(125, 73), "190", townName(town(dwellingDestination)),
		[this]() { chooseTown("Destination", false, ObjectInstanceID::NONE,
			[](CaravanWindow & self, ObjectInstanceID id) { self.dwellingDestination = id; }); },
		town(dwellingDestination) != nullptr);

	label(Point(30, 120), "Dwelling and creature", 236, true);
	label(Point(272, 120), "Available", 80, true);
	label(Point(345, 120), "Cost per creature", 144, true);
	label(Point(479, 120), "Arrival", 83, true);
	label(Point(564, 120), "Quantity", 72, true);
	if(dwellingChoices.empty())
		label(Point(335, 236), "You own no external creature dwellings.", 570, false, true);

	const int maximum = lastPage(dwellingChoices.size(), dwellingPageSize);
	dwellingPage = std::clamp(dwellingPage, 0, maximum);
	for(int row = 0; row < dwellingPageSize; ++row)
	{
		const size_t index = static_cast<size_t>(dwellingPage * dwellingPageSize + row);
		if(index >= dwellingChoices.size())
			break;
		const auto & choice = dwellingChoices[index];
		const int y = 143 + row * 42;
		const auto & order = choice.order;
		const auto selected = dwellingOrders.find({order.dwelling, order.row, order.creature});
		const int remaining = dwellingAmount(order);
		const auto * source = dynamic_cast<const CGDwelling *>(GAME->interface()->cb->getObj(order.dwelling, false));
		const auto unitCost = source ? source->getTotalRecruitmentCost(order.creature, 1) : TResources{};

		portrait(Point(30, y), order.creature, true, selected != dwellingOrders.end());
		label(Point(72, y + 1), choice.name, 195, true);
		label(Point(72, y + 18), creatureName(order.creature), 195);
		label(Point(284, y + 12), std::to_string(choice.available), 54);
		label(Point(345, y + 12), costText(Costs(unitCost.begin(), unitCost.end())), 126);
		label(Point(479, y + 12), choice.days ? travelTime(*choice.days) : "No route", 83);
		const bool canChange = canIssue() && (selected != dwellingOrders.end() || (choice.days && remaining > 0));
		button(Point(557, y), "80", selected == dwellingOrders.end() ? "Select" : std::to_string(selected->second.count),
			[this, item = choice]() { chooseDwellingAmount(item); }, canChange, selected != dwellingOrders.end());
	}
	pageControls(dwellingPage, maximum, [this](int step) { dwellingPage += step; scheduleRefresh(); });

	bool affordable;
	const auto total = dwellingCost(affordable);
	std::string details = requestStatus;
	if(details.empty() && !dwellingOrders.empty())
		details = affordable ? "Total " + costText(total) : "Review the selected stock, route, or resources.";
	else if(details.empty() && !GAME->interface()->makingTurn)
		details = "Caravans can be sent during your turn.";
	else if(details.empty() && !dwellingChoices.empty()
		&& std::ranges::none_of(dwellingChoices, [](const DwellingChoice & item) { return item.days.has_value(); }))
		details = "No route through explored, passable terrain.";
	label(Point(31, 429), details, 330);
	button(Point(370, 422), "190", "Dispatch caravans", [this]() { dispatchDwellings(); },
		canIssue() && !dwellingOrders.empty() && affordable);
}

void CaravanWindow::drawTownTransfer()
{
	const auto * origin = town(originTown);
	const auto * destination = town(townDestination);
	const bool garrisonAvailable = origin && caravans::isTownGarrisonAvailable(*origin);
	label(Point(30, 84), "Origin", 63, true);
	button(Point(92, 73), "190", townName(origin),
		[this]() { chooseTown("Origin town", true, ObjectInstanceID::NONE,
			[](CaravanWindow & self, ObjectInstanceID id)
			{
				const auto oldOrigin = self.originTown;
				self.originTown = id;
				if(oldOrigin != id)
				{
					if(self.townDestination == id)
						self.townDestination = oldOrigin;
					self.townOrders.clear();
				}
			}); }, origin != nullptr);
	label(Point(357, 84), "Destination", 94, true);
	button(Point(446, 73), "190", townName(destination),
		[this]() { chooseTown("Destination", false, originTown,
			[](CaravanWindow & self, ObjectInstanceID id) { self.townDestination = id; }); }, destination != nullptr);

	label(Point(335, 137), townRoute ? "Estimated arrival in " + travelTime(*townRoute)
		: (!origin || !destination ? "Select two friendly towns." : "No route through explored, passable terrain."), 570, false, true);
	label(Point(335, 167), "Origin garrison", 570, true, true);
	bool valid = !townOrders.empty();
	for(int index = 0; index < GameConstants::ARMY_SIZE; ++index)
	{
		const SlotID slot(index);
		const auto * creature = origin ? origin->getCreature(slot) : nullptr;
		const auto order = townOrders.find(slot);
		const bool selected = order != townOrders.end();
		const int available = creature ? origin->getStackCount(slot) : 0;
		const CreatureID creatureId = creature ? creature->getId() : CreatureID::NONE;
		if(selected)
			valid &= order->second.creature == creatureId && order->second.count <= available;

		const int x = 37 + index * 86;
		portrait(Point(x + 10, 192), creatureId, false, selected);
		label(Point(x + 39, 275), creature ? std::to_string(available) : "Empty", 78, false, true);
		if(creature || selected)
		{
			const auto quantity = selected ? std::to_string(order->second.count) : "Select";
			button(Point(x, 294), "80", quantity,
				[this, slot, creatureId, available]() { chooseTownAmount({slot, creatureId, 0}, available); },
				canIssue() && garrisonAvailable && (selected || townRoute.has_value()), selected);
		}
	}

	std::string details = requestStatus;
	if(details.empty() && !townOrders.empty() && !valid)
		details = "The origin garrison changed. Review selected stacks.";
	else if(details.empty() && origin && !garrisonAvailable)
		details = "The origin garrison is committed to battle.";
	else if(details.empty() && !GAME->interface()->makingTurn)
		details = "Caravans can be sent during your turn.";
	label(Point(31, 429), details, 330);
	button(Point(370, 422), "190", "Dispatch transfer", [this]() { dispatchTownTransfer(); },
		canIssue() && garrisonAvailable && valid && townRoute.has_value());
}

void CaravanWindow::drawTransit()
{
	const auto active = journeys();
	if(active.empty())
	{
		selectedJourney.reset();
		label(Point(335, 230), "No active caravans.", 570, false, true);
		label(Point(31, 429), requestStatus, 530);
		return;
	}
	const int maximum = lastPage(active.size(), transitPageSize);
	transitPage = std::clamp(transitPage, 0, maximum);
	const auto first = active.begin() + transitPage * transitPageSize;
	const auto last = first + std::min<size_t>(std::distance(first, active.end()), transitPageSize);
	auto selected = std::find_if(first, last, [this](const auto * item) { return selectedJourney == item->id; });
	if(selected == last)
		selected = first;
	const auto * journey = *selected;
	selectedJourney = journey->id;

	label(Point(30, 85), "Active caravans   " + std::to_string(active.size()), 300, true);
	for(auto it = first; it != last; ++it)
	{
		const auto * item = *it;
		const auto * destination = town(item->destination);
		const int y = 129 + static_cast<int>(std::distance(first, it)) * 44;
		button(Point(30, y), "190", item->originName + " - " + townName(destination),
			[this, id = item->id]() { selectedJourney = id; scheduleRefresh(); }, true, item == journey);
	}
	pageControls(transitPage, maximum, [this](int step) { transitPage += step; scheduleRefresh(); });
	content.push_back(std::make_shared<TransparentFilledRectangle>(Rect(234, 115, 2, 290), Colors::METALLIC_GOLD));

	const auto * destination = town(journey->destination);
	const auto * recallTown = town(journey->origin);
	const auto & callback = *GAME->interface()->cb;
	label(Point(248, 129), "Origin", 89, true);
	label(Point(342, 129), journey->originName, 290);
	label(Point(248, 151), "Destination", 89, true);
	label(Point(342, 151), townName(destination), 290);
	label(Point(248, 173), "Status", 89, true);
	label(Point(342, 173), statusText(journey->status), 290);
	label(Point(248, 195), "Remaining", 89, true);
	label(Point(342, 195), travelTime(journey->remainingDays), 290);
	label(Point(248, 217), "Travelled", 89, true);
	label(Point(342, 217), std::to_string(journey->travelled) + " movement points", 290);
	if(destination && (journey->status == caravans::Status::Travelling
		|| journey->status == caravans::Status::AwaitingGarrisonSpace))
	{
		if(const auto estimate = callback.estimateCaravanTravel(journey->id, destination))
		{
			constexpr int barWidth = 294;
			const uint64_t total = estimate->movementCost + journey->travelled;
			const int fill = total == 0 ? barWidth : static_cast<int>(barWidth * uint64_t{journey->travelled} / total);
			content.push_back(std::make_shared<TransparentFilledRectangle>(Rect(340, 234, barWidth + 2, 7),
				ColorRGBA(0, 0, 0, 150), Colors::METALLIC_GOLD));
			if(fill > 0)
				content.push_back(std::make_shared<TransparentFilledRectangle>(Rect(341, 235, fill + 1, 5), Colors::YELLOW));
		}
	}
	label(Point(248, 253), "Cargo", 90, true);
	drawTransitCargo(*journey);

	const bool awaitingDestination = journey->status == caravans::Status::AwaitingRedirection;
	const auto excluded = awaitingDestination ? ObjectInstanceID::NONE : journey->destination;
	const bool recall = canIssue() && (journey->origin != journey->destination || awaitingDestination)
		&& callback.isCaravanDestination(recallTown);
	button(Point(246, 367), "190", "Redirect to town",
		[this, id = journey->id, excluded]() { chooseTown("Redirect caravan", false, excluded,
			[id](CaravanWindow & self, ObjectInstanceID townId) { self.redirect(id, townId); }); },
		canIssue() && !towns(false, excluded).empty());
	button(Point(446, 367), "190", "Recall to origin",
		[this, id = journey->id, origin = journey->origin]() { redirect(id, origin); }, recall);
	label(Point(31, 429), requestStatus, 530);
}

void CaravanWindow::drawTransitCargo(const caravans::Caravan & caravan)
{
	std::map<CreatureID, int64_t> cargo;
	for(const auto & stack : caravan.cargo)
		if(stack)
			cargo[stack->getId()] += stack->getCount();
	int x = 248;
	for(const auto & [creature, count] : cargo)
	{
		portrait(Point(x, 276), creature, true);
		label(Point(x + 16, 321), std::to_string(count), 52, false, true);
		x += 55;
	}
}

int CaravanWindow::dwellingAmount(const caravans::DwellingOrder & order) const
{
	const auto choice = std::ranges::find_if(dwellingChoices, [&order](const DwellingChoice & candidate)
	{
		return candidate.order.dwelling == order.dwelling && candidate.order.row == order.row
			&& candidate.order.creature == order.creature;
	});
	if(choice == dwellingChoices.end())
		return 0;
	int64_t stock = choice->available;
	for(const auto & [key, other] : dwellingOrders)
		if(other.dwelling == order.dwelling && other.row == order.row && other.creature != order.creature)
			stock -= other.count;
	const auto & callback = *GAME->interface()->cb;
	auto remaining = callback.getResourceAmount();
	for(const auto & [key, other] : dwellingOrders)
	{
		if(key == DwellingChoiceKey{order.dwelling, order.row, order.creature})
			continue;
		const auto * dwelling = dynamic_cast<const CGDwelling *>(callback.getObj(other.dwelling, false));
		if(!dwelling || dwelling->getOwner() != owner)
			continue;
		const auto cost = dwelling->getTotalRecruitmentCost(other.creature, 1);
		for(size_t resource = 0; resource < remaining.size(); ++resource)
			remaining[resource] = static_cast<TResource>(std::max<int64_t>(0,
				int64_t{remaining[resource]} - int64_t{cost[resource]} * other.count));
	}
	const auto * source = dynamic_cast<const CGDwelling *>(callback.getObj(order.dwelling, false));
	return source ? source->getRecruitmentAmount(order.creature, remaining,
		static_cast<int>(std::max<int64_t>(0, stock))) : 0;
}

void CaravanWindow::chooseDwellingAmount(const DwellingChoice & choice)
{
	if(!canIssue())
		return;
	const auto & order = choice.order;
	const auto key = DwellingChoiceKey{order.dwelling, order.row, order.creature};
	const int available = dwellingAmount(order);
	const auto found = dwellingOrders.find(key);
	if(available <= 0)
	{
		dwellingOrders.erase(key);
		scheduleRefresh();
		return;
	}

	const int current = found == dwellingOrders.end() ? 0 : std::min(found->second.count, available);
	auto choose = [window = weak_from_this(), key, order](int, int count)
	{
		if(const auto self = window.lock(); self && self->canIssue())
		{
			if(count > 0)
			{
				auto selected = order;
				selected.count = count;
				self->dwellingOrders[key] = selected;
			}
			else
				self->dwellingOrders.erase(key);
			self->requestStatus.clear();
			self->scheduleRefresh();
		}
	};
	ENGINE->windows().createAndPushWindow<CSplitWindow>(order.creature.toCreature(), std::move(choose), 0, 0,
		available - current, current, CSplitWindowOwner{nullptr, choice.name, {}},
		CSplitWindowOwner{nullptr, "Caravan", {}}, false);
}

void CaravanWindow::chooseTownAmount(const caravans::TownOrder & order, int available)
{
	if(!canIssue())
		return;
	if(available <= 0)
	{
		townOrders.erase(order.slot);
		scheduleRefresh();
		return;
	}
	const auto found = townOrders.find(order.slot);
	const int current = found == townOrders.end() || found->second.creature != order.creature
		? 0 : std::min(found->second.count, available);
	auto choose = [window = weak_from_this(), origin = originTown, order](int, int count)
	{
		if(const auto self = window.lock(); self && self->canIssue() && self->originTown == origin)
		{
			const auto * source = self->town(origin);
			if(!source || source->getOwner() != self->owner
				|| !caravans::isTownGarrisonAvailable(*source)
				|| source->getCreature(order.slot) != order.creature.toCreature()
				|| count > source->getStackCount(order.slot))
			{
				self->requestStatus = "The origin garrison changed. Review selected stacks.";
				self->scheduleRefresh();
				return;
			}
			if(count > 0)
			{
				auto selected = order;
				selected.count = count;
				self->townOrders[order.slot] = selected;
			}
			else
				self->townOrders.erase(order.slot);
			self->requestStatus.clear();
			self->scheduleRefresh();
		}
	};
	ENGINE->windows().createAndPushWindow<CSplitWindow>(order.creature.toCreature(), std::move(choose), 0, 0,
		available - current, current, CSplitWindowOwner{town(originTown), townName(town(originTown)), order.slot},
		CSplitWindowOwner{nullptr, "Caravan", {}}, false);
}

void CaravanWindow::dispatchDwellings()
{
	if(!canIssue() || dwellingOrders.empty())
		return;
	bool affordable;
	dwellingCost(affordable);
	if(!affordable)
	{
		scheduleRefresh();
		return;
	}
	std::vector<caravans::DwellingOrder> orders;
	for(const auto & [key, order] : dwellingOrders)
		orders.push_back(order);
	setPending(GAME->interface()->cb->dispatchDwellingCaravans(dwellingDestination, orders), caravans::Action::Recruit);
}

void CaravanWindow::dispatchTownTransfer()
{
	const auto * origin = town(originTown);
	if(!canIssue() || !townRoute || townOrders.empty() || !origin || !caravans::isTownGarrisonAvailable(*origin))
		return;
	std::vector<caravans::TownOrder> orders;
	for(const auto & [slot, order] : townOrders)
	{
		if(order.count <= 0 || origin->getCreature(slot) != order.creature.toCreature()
			|| order.count > origin->getStackCount(slot))
		{
			requestStatus = "The origin garrison changed. Review selected stacks.";
			scheduleRefresh();
			return;
		}
		orders.push_back(order);
	}
	setPending(GAME->interface()->cb->dispatchTownCaravan(originTown, townDestination, orders), caravans::Action::Transfer);
}

void CaravanWindow::redirect(uint32_t id, ObjectInstanceID destination)
{
	if(canIssue())
		setPending(GAME->interface()->cb->redirectCaravan(id, destination), caravans::Action::Redirect);
}
