/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/NewHorizonsSoulChain.h"
#include "../../lib/constants/EntityIdentifiers.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace spells
{
class Caster;
}

struct StormOfDaggersTargetPreview
{
	uint32_t unitId = 0;
	std::string name;
	std::optional<int64_t> projectedDamage;
};

struct TeleportPreviewCasterIdentity
{
	const spells::Caster * caster = nullptr;
	PlayerColor actionController = PlayerColor::CANNOT_DETERMINE;
	int32_t treeVersion = -1;
};

struct StormOfDaggersSelectionPreview
{
	int32_t selectedTargetCount = 0;
	int32_t maximumTargetCount = 5;
	int64_t totalDamagePool = 0;
	int64_t rawDamagePerTarget = 0;
	bool poolAvailable = false;
	bool canConfirm = false;
	std::string status;
	std::vector<StormOfDaggersTargetPreview> targets;
};

struct SoulChainTargetPreview
{
	uint32_t unitId = 0;
	std::string name;
};

struct SoulChainSelectionPreview
{
	int32_t selectedTargetCount = 0;
	int32_t maximumTargetCount = newHorizonsSoulChain::MAX_TARGETS;
	bool canConfirm = false;
	std::string status;
	std::vector<SoulChainTargetPreview> targets;
};

struct ChainLightningRecipientPreview
{
	int32_t hopNumber = 0;
	uint32_t unitId = 0;
	BattleHex position = BattleHex::INVALID;
	BattleHex occupiedHex = BattleHex::INVALID;
	int64_t cumulativeDamage = 0;
	int64_t projectedDamage = 0;
	int64_t projectedHealing = 0;
	bool friendly = false;
	int64_t estimatedKills = 0;
};

struct ChainLightningPreview
{
	bool active = false;
	bool assumesNoResistance = false;
	BattleHex aimedHex = BattleHex::INVALID;
	SpellID spell = SpellID::NONE;
	uint64_t castingSession = 0;
	std::vector<ChainLightningRecipientPreview> recipients;
	std::string consoleText;
};

struct PhantomArmyPlacementPreview
{
	BattleHex landingHex = BattleHex::INVALID;
	BattleHexArray footprint;
};
