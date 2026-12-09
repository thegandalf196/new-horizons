/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "BattleHex.h"
#include <cstdint>
#include <stdexcept>

class JsonSerializeFormat;
class JsonNode;

namespace battle
{
/// Hellforge burning-hex state, owned by the struck stack.
/// Arms at the stack's next activation (Wait preserves armed); if the stack ends
/// that activation still on `hex`, it takes Fire damage and the ignition clears.
struct DLL_LINKAGE CartIgnitionState
{
	BattleHex hex = BattleHex::INVALID;
	int64_t damage = 0;
	uint32_t source = 0;
	bool armed = false;

	bool operator==(const CartIgnitionState &) const = default;
	bool empty() const noexcept;
	void clear() noexcept { *this = {}; }
	/// Arms an un-armed ignition at the start of the stack's next activation (Wait keeps armed).
	void beginActivation(bool resumedWait) noexcept;
	/// Applies a stronger ignition on the struck hex; weaker hits leave an existing ignition intact.
	bool apply(BattleHex targetHex, int64_t fireDamage, uint32_t attackerId) noexcept;
	void validate() const;
	void serializeJson(JsonSerializeFormat & handler);

	template<typename Handler> void serialize(Handler & handler)
	{
		if(handler.saving)
		{
			validate();
			if(!empty() && !handler.hasFeature(Handler::Version::NEW_HORIZONS_ON_HIT_CART_EFFECTS))
				throw std::runtime_error("Cannot discard a Hellforge ignition in an older format");
		}
		if(!handler.hasFeature(Handler::Version::NEW_HORIZONS_ON_HIT_CART_EFFECTS))
		{
			if(!handler.saving)
				clear();
			return;
		}
		handler & hex;
		handler & damage;
		handler & source;
		handler & armed;
		if(!handler.saving)
			validate();
	}
};

DLL_LINKAGE CartIgnitionState parseCartIgnitionUnitState(const JsonNode & unit);
DLL_LINKAGE bool hasCartIgnitionUnitState(const JsonNode & unit);
}
