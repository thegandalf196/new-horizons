/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleHex.h"
#include "../../lib/battle/BattleHexArray.h"
#include <cstdint>
#include <optional>
#include <string>

class BattleInterface;
class CStack;

/// Client battlefield targeting and status preview for First Aid Tent actions,
/// including slice-C2 area targeting (Rampart, Necropolis), automatic multi-target
/// (Conflux) and two-step selection (Inferno Pain Altar, Dungeon Shadow Apothecary).
class BattleTentTargeting
{
	BattleInterface & owner;
	std::optional<uint32_t> selectedUnitId;

public:
	struct HighlightSet
	{
		BattleHexArray candidates;
		BattleHexArray emphasis;
		bool active() const { return !candidates.empty() || !emphasis.empty(); }
	};

	explicit BattleTentTargeting(BattleInterface & owner);

	void reset();
	bool hasSelection() const { return selectedUnitId.has_value(); }
	bool cancelSelection();

	bool isLegal(const CStack * healer, const CStack * targetStack, bool targetStackOwned,
		const BattleHex & targetHex) const;
	void realize(const CStack * healer, const CStack * targetStack, const BattleHex & targetHex);
	std::string statusMessage(const CStack * healer, const CStack * targetStack,
		const BattleHex & targetHex, int lineWidth) const;
	std::string blockedMessage(const CStack * healer) const;
	void setCursor(const CStack * healer, const BattleHex & targetHex) const;
	HighlightSet highlights(const CStack * healer, const BattleHex & hoveredHex) const;
};
