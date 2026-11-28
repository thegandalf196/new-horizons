/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../bonuses/Bonus.h"
#include <string_view>
#include <vector>
class JsonNode;
class ServerCallback;
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace spells::curePhysical
{
/// Shared historical living-body admission, unchanged by physical status kinds.
DLL_LINKAGE bool livingTarget(const battle::Unit * unit);
DLL_LINKAGE bool validKind(std::string_view kind);
DLL_LINKAGE std::vector<Bonus> graveDustRemoval(const battle::Unit & unit);
/// One outcome per currently eligible named affliction, independent of internal effect count.
DLL_LINKAGE std::vector<std::string> eligibleKinds(const JsonNode & rules, const battle::Unit * unit);
/// Apply one already selected logical outcome, without querying RNG. Shared by live and detached evaluation.
DLL_LINKAGE void applyRemoval(ServerCallback & server, const CBattleInfoCallback & battle,
	const battle::Unit & unit, std::string_view kind);
DLL_LINKAGE std::string displayName(std::string_view kind);
DLL_LINKAGE bool present(const JsonNode & rules, const battle::Unit & unit, std::string_view kind);
}
