/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CWindowObject.h"
#include "../../lib/caravan/Caravan.h"

#include <array>
#include <map>
#include <tuple>

class CButton;
class CGTownInstance;
struct PackageApplied;

class CaravanWindow final : public CWindowObject, public std::enable_shared_from_this<CaravanWindow>
{
	enum class Tab { Dwellings, Towns, Transit };

	using Costs = std::vector<int64_t>;
	using DwellingChoiceKey = std::tuple<ObjectInstanceID, int32_t, CreatureID>;

	struct DwellingChoice
	{
		caravans::DwellingOrder order;
		int available;
		std::string name;
		std::optional<int> days;
	};

	struct Pending
	{
		uint32_t id;
		caravans::Action action;
	};

	PlayerColor owner;
	Tab tab = Tab::Dwellings;
	ObjectInstanceID dwellingDestination;
	ObjectInstanceID originTown;
	ObjectInstanceID townDestination;
	std::map<DwellingChoiceKey, caravans::DwellingOrder> dwellingOrders;
	std::map<SlotID, caravans::TownOrder> townOrders;
	std::vector<DwellingChoice> dwellingChoices;
	std::optional<int> townRoute;
	std::optional<uint32_t> selectedJourney;
	std::optional<Pending> pendingRequest;
	int dwellingPage = 0;
	int transitPage = 0;
	bool refreshScheduled = false;
	std::string requestStatus;

	std::vector<std::shared_ptr<CIntObject>> chrome;
	std::vector<std::shared_ptr<CIntObject>> content;
	std::array<std::shared_ptr<CButton>, 3> tabs;

	void scheduleRefresh();
	void refresh();
	void changeTab(Tab next);
	void refreshDwellingChoices();
	void drawDwellings();
	void drawTownTransfer();
	void drawTransit();
	void drawTransitCargo(const caravans::Caravan & caravan);

	void label(Point at, const std::string & text, int maxWidth, bool heading = false, bool centred = false);
	void button(Point at, const std::string & size, const std::string & text,
		const std::function<void()> & action, bool enabled = true, bool selected = false);
	void portrait(Point at, CreatureID creature, bool small, bool selected = false);
	void pageControls(int current, int maximum, const std::function<void(int)> & turnPage);

	const CGTownInstance * town(ObjectInstanceID id) const;
	std::vector<const CGTownInstance *> towns(bool onlyOwned, ObjectInstanceID excluded) const;
	std::vector<const caravans::Caravan *> journeys() const;
	std::optional<int> routeDays(const int3 & from, const CGTownInstance * to) const;
	Costs dwellingCost(bool & affordable) const;
	static std::string costText(const Costs & costs);
	static std::string townName(const CGTownInstance * town);
	static std::string travelTime(int days);
	static std::string statusText(caravans::Status status);
	bool canIssue() const;

	void chooseTown(const std::string & title, bool onlyOwned, ObjectInstanceID excluded,
		const std::function<void(CaravanWindow &, ObjectInstanceID)> & finished);
	void chooseDwellingAmount(const DwellingChoice & choice);
	int dwellingAmount(const caravans::DwellingOrder & order) const;
	void chooseTownAmount(const caravans::TownOrder & order, int available);
	void dispatchDwellings();
	void dispatchTownTransfer();
	void redirect(uint32_t id, ObjectInstanceID destination);
	void setPending(int request, caravans::Action action);
	void requestApplied(uint32_t request, bool result);

public:
	explicit CaravanWindow(ObjectInstanceID openedFrom);
	void activate() override;
	static void stateChanged(PlayerColor player);
	static void mapStateChanged();
	static void requestRealized(PlayerColor player, const PackageApplied & request);
};
