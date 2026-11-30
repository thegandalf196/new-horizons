/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>
#include <stdexcept>

class JsonSerializeFormat;
class JsonNode;
namespace battle
{
/// Recipient-owned equipment effects. Their clocks follow normal activations,
/// independently of the Tent's continued survival or spell-effect lifetimes.
struct DLL_LINKAGE TentRiderState
{
	int64_t grovePendingHP = 0;
	int64_t wardRemainingHP = 0;
	int32_t painReturnBasisPoints = 0;
	int32_t apothecaryBasisPoints = 0;
	int32_t yurtBasisPoints = 0;
	int32_t hutReductionBasisPoints = 0;
	int32_t sanctuaryBasisPoints = 0;
	bool outgoingArmed = false;
	bool normalActivation = false;
	bool selectedAttack = false;
	uint32_t primaryTarget = 0;

	bool operator==(const TentRiderState &) const = default;
	bool empty() const noexcept;
	void clear() noexcept { *this = {}; }
	/// A Wait continuation retains both pending healing and outgoing preparation.
	/// Incoming protection and Grove's single tick end only at a fresh normal slot.
	int64_t beginNormal(bool resumedWait);
	void beginExtra() noexcept { normalActivation = false; }
	void completeNormal(bool waiting);
	void endRound();
	int64_t absorbHostileSpell(int64_t & damage);
	void validate() const;
	void serializeJson(JsonSerializeFormat & handler);
	template<typename Handler> void serialize(Handler & handler)
	{
		if(handler.saving)
		{
			validate();
			if(!empty() && !handler.hasFeature(Handler::Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT))
				throw std::runtime_error("Cannot discard Tent equipment state in an older format");
		}
		if(!handler.hasFeature(Handler::Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT))
		{
			if(!handler.saving) clear();
			return;
		}
		handler & grovePendingHP;
		handler & wardRemainingHP;
		handler & painReturnBasisPoints;
		handler & apothecaryBasisPoints;
		handler & yurtBasisPoints;
		handler & hutReductionBasisPoints;
		handler & sanctuaryBasisPoints;
		handler & outgoingArmed;
		handler & normalActivation;
		handler & selectedAttack;
		handler & primaryTarget;
		if(!handler.saving) validate();
	}
};
/// Typed packet preflight for format 1177, accepting absent historical state.
DLL_LINKAGE TentRiderState parseTentRiderUnitState(const JsonNode & unit);
DLL_LINKAGE bool hasTentRiderUnitState(const JsonNode & unit);
}
