/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../int3.h"

class IGameInfoCallback;
class CGCreature;
class CGHeroInstance;
class CGObjectInstance;
struct CGPathNode;

/// Which neutral wandering army a hero meets by moving. The server decides fights
/// with `attackingGuard`; the client uses the rest to ask the player beforehand.
namespace neutralEncounter
{
/// The guard that attacks `hero` on arrival at `tile`: of those that neither
/// Peacemaker nor Elusive lets the hero pass, the tile's own guard comes first.
DLL_LINKAGE const CGObjectInstance * attackingGuard(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero, const int3 & tile);

/// The wandering army the hero contacts by moving one step to `node`, or null.
/// Follows the order of the server's movement: embarking and passing over a tile
/// meet nobody, an object that blocks the tile is visited without its guards, and
/// a guard comes before anything else on the tile. An army the player does not see
/// is not reported.
DLL_LINKAGE const CGCreature * armyMetAt(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero, const CGPathNode & node);

/// True when the hero can end a movement on `node` and stay there.
DLL_LINKAGE bool canStandAt(const CGPathNode & node);

/// The wandering army met between `nodes[from]`, where the hero stands, and the next
/// node where the hero could stop instead. `nodes` are in path order: the destination
/// first, the start last. Null when that stretch is free or needs another turn.
DLL_LINKAGE const CGCreature * armyMetBeforeNextStop(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero,
	const std::vector<CGPathNode> & nodes, size_t from);

/// The wandering army the player has to be asked about before `hero` leaves `nodes[from]`.
/// Null when the question is switched off, for a computer player's hero, and for
/// `agreed`, the army the player already chose to fight.
DLL_LINKAGE const CGCreature * armyToAskAbout(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero,
	const std::vector<CGPathNode> & nodes, size_t from, bool questionEnabled, ObjectInstanceID agreed);

/// What the player chose for one coming fight with one neutral army.
struct FightChoice
{
	ObjectInstanceID army;
	bool quickCombat = false;
};

/// Whether the fight against `army` is to be resolved as quick combat: the player's
/// choice for this very army, otherwise the general setting.
DLL_LINKAGE bool wantsQuickCombat(const std::optional<FightChoice> & choice, ObjectInstanceID army, bool generalSetting);
}
