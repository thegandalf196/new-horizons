/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>
#include <stdexcept>

class JsonSerializeFormat;
class JsonNode;
namespace battle
{
/// The Shaman's Yurt tonic, owned by its recipient. It arms at the recipient's
/// next normal activation; the first melee strike of that activation that
/// removes HP spends it, and the end of that activation discards it unused.
/// The faction riders of formats 1177 to 1197 are retired: older data is read
/// and discarded (see serialize).
struct DLL_LINKAGE TentRiderState
{
	int32_t tonicBasisPoints = 0;
	int64_t tonicCapHP = 0;
	bool tonicArmed = false;

	bool operator==(const TentRiderState &) const = default;
	bool empty() const noexcept;
	void clear() noexcept { *this = {}; }
	/// A Wait continuation keeps the armed tonic; a fresh normal slot arms a held one.
	void beginNormal(bool resumedWait) noexcept;
	/// Extra activations never use the tonic.
	void beginExtra() noexcept { tonicArmed = false; }
	/// An armed tonic is spent or discarded when its normal activation ends.
	void completeNormal(bool waiting) noexcept;
	/// A tonic armed in an activation that never completed is discarded.
	void endRound() noexcept;
	void validate() const;
	void serializeJson(JsonSerializeFormat & handler);
	template<typename Handler> void serialize(Handler & handler)
	{
		if(handler.saving)
		{
			validate();
			if(!empty() && !handler.hasFeature(Handler::Version::NEW_HORIZONS_TENT_ACTIONS))
				throw std::runtime_error("Cannot discard a Tent tonic in an older format");
		}
		if(!handler.hasFeature(Handler::Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT))
		{
			if(!handler.saving) clear();
			return;
		}
		if(!handler.hasFeature(Handler::Version::NEW_HORIZONS_TENT_ACTIONS))
		{
			serializeRetiredRiders(handler);
			return;
		}
		handler & tonicBasisPoints;
		handler & tonicCapHP;
		handler & tonicArmed;
		if(!handler.saving) validate();
	}

private:
	/// Formats 1177 to 1197 stored seven faction riders and their activation clocks.
	/// Their mechanics are retired, so a reader discards them and a writer emits the
	/// empty layout (a non-empty tonic was refused above).
	template<typename Handler> void serializeRetiredRiders(Handler & handler)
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
		if(!handler.saving)
			clear();
	}
};
/// Typed packet preflight, accepting absent and retired historical keys.
DLL_LINKAGE TentRiderState parseTentRiderUnitState(const JsonNode & unit);
DLL_LINKAGE bool hasTentRiderUnitState(const JsonNode & unit);
}
