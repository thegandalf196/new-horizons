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
		}
		handler & tonicBasisPoints;
		handler & tonicCapHP;
		handler & tonicArmed;
		if(!handler.saving) validate();
	}

};
/// Typed packet preflight, accepting absent and retired historical keys.
DLL_LINKAGE TentRiderState parseTentRiderUnitState(const JsonNode & unit);
DLL_LINKAGE bool hasTentRiderUnitState(const JsonNode & unit);
}
