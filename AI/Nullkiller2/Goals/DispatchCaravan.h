/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CGoal.h"
#include "../Analyzers/DangerHitMapAnalyzer.h"
#include "../../../lib/caravan/Caravan.h"
#include <variant>

namespace NK2AI::Goals
{

class DLL_EXPORT DispatchCaravan final : public ElementarGoal<DispatchCaravan>
{
public:
	using Order = std::variant<std::vector<caravans::DwellingOrder>, std::vector<caravans::TownOrder>, uint32_t>;

	DispatchCaravan(const CGTownInstance & destination, ObjectInstanceID origin, Order order,
		int arrivalDays, uint64_t projectedStrength, const HitMapInfo * threat = nullptr);

	bool operator==(const DispatchCaravan & other) const override;
	std::string toString() const override;
	void accept(AIGateway * aiGw) override;
	bool isObjectAffected(ObjectInstanceID id) const override;
	std::vector<ObjectInstanceID> getAffectedObjects() const override;

	const Order & getOrder() const { return order; }
	ObjectInstanceID getDestination() const { return destination; }
	int getArrivalDays() const { return arrivalDays; }
	uint64_t getProjectedStrength() const { return projectedStrength; }

private:
	ObjectInstanceID destination;
	ObjectInstanceID origin;
	Order order;
	int arrivalDays;
	uint64_t projectedStrength;
	std::optional<HitMapInfo> threat;
	ObjectInstanceID threatHero = ObjectInstanceID::NONE;
	int3 threatPosition;
	bool refreshThreat(const Nullkiller & ai, const CGTownInstance & target);
};

}
