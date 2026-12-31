/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../ResourceSet.h"
#include "../bonuses/Bonus.h"
#include "../constants/EntityIdentifiers.h"
#include "../entities/creature/NewHorizonsRecruitmentTraining.h"

#include <array>
#include <map>
#include <memory>
#include <set>
#include <vector>

class CBonusSystemNode;
class CGameState;
class CGHeroInstance;

namespace tournament
{
/// The two heroes and their owners as they were on the morning of a scheduled fight, put back when it ends.
/// It holds only what a battle writes outside BattleInfo: the troops themselves are never touched, because a
/// tournament fight skips the results of an ordinary battle. Never saved, since a game cannot be saved in battle.
class DLL_LINKAGE FightSnapshot
{
	struct NodeState
	{
		std::vector<std::shared_ptr<Bonus>> bonuses;
		std::vector<std::pair<si32, si16>> values; ///< val and turnsRemain, in the same order
	};
	struct HeroState
	{
		ObjectInstanceID id;
		PlayerColor owner;
		int32_t normalSpellPoints = 0;
		int32_t bufferSpellPoints = 0;
		int movement = 0;
		TExpType experience = 0;
		int64_t lastCombatDay = -1;
		int32_t drillWeek = -1;
		int32_t pursuitMarchDay = -1;
		int32_t forcedMarchDay = -1;
		int32_t forcedMarchPenaltyDay = -1;
		std::set<SpellID> spells;
		std::map<SlotID, newHorizonsTraining::Receipt> training;
		NodeState bonuses;
		std::map<ArtifactInstanceID, NodeState> artifacts;
		ResourceSet resources;
	};
	std::array<HeroState, 2> heroes;

	static NodeState captureNode(const CBonusSystemNode & node);
	static void restoreNode(CBonusSystemNode & node, const NodeState & state);
	static HeroState captureHero(const CGameState & gs, const CGHeroInstance & hero);
	static void restoreHero(CGameState & gs, const HeroState & state);

public:
	FightSnapshot(const CGameState & gs, const CGHeroInstance & first, const CGHeroInstance & second);
	void restore(CGameState & gs) const;
};
}
