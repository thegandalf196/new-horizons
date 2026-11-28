/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleSide.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <cstddef>
#include <string>
#include <memory>
#include <utility>
#include <vector>
class CBattleInfoCallback;
class CGHeroInstance;
class CSpell;
class PossibleSpellcast;
namespace battle { class Unit; }
namespace spells { class BattleCast; class Mechanics; }
namespace heroSpellVariants
{
struct Prepared
{
	int maxOvercharge;
	bool canUseSelectiveDispel;
	bool canUseTemporalField;
	std::vector<int32_t> shadowGiftChoices;
};
/// Existing variant discovery only; preserves traversal and stable choice order.
/// Does not generate spell targets or evaluate a cast.
/// Exact target-aware new-policy mana/legality after selected Purify choices.
/// Legacy candidates retain their original earlier admission path.
bool targetAdmitted(const PossibleSpellcast &, spells::BattleCast &,
	std::unique_ptr<spells::Mechanics> &);
bool activationForfeitChanged(const battle::Unit &, const battle::Unit &);
bool recoveredCreatureActivation(const std::string & kind, const battle::Unit & before, const battle::Unit & after);
struct CureOutcomeGroup
{
	size_t first;
	size_t count;
};
/// Each group represents one outward action and all uniformly likely cleanse outcomes.
std::vector<CureOutcomeGroup> expandCureOutcomes(std::vector<PossibleSpellcast> &, const CBattleInfoCallback &);
/// Missing or partial outcomes cannot make the completed subset look more attractive.
void combineCureOutcomes(std::vector<PossibleSpellcast> &, const std::vector<CureOutcomeGroup> &);
Prepared prepare(const CBattleInfoCallback &, const CGHeroInstance *, const CSpell *, BattleSide);
}
