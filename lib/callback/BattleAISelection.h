/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt and AUTHORS. */
#pragma once

#include "../../Global.h"
#include "../constants/EntityIdentifiers.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

VCMI_LIB_NAMESPACE_BEGIN
class JsonNode;
VCMI_LIB_NAMESPACE_END

/// Single owner of the rule "which controller plays this seat".
///
/// Every game uses the New Horizons controllers. The `ai.*` values a profile may
/// still carry from older versions are not an input: no function here reads them.
/// The only way to select another registered controller is an explicit headless
/// command-line option, kept in the non-persisted `session` settings node.
namespace battleAISelection
{
inline constexpr std::string_view defaultAdventureAI = "HorizonsAI";
inline constexpr std::string_view defaultBattleAI = "HorizonsBattleAI";

/// Existing human quick-combat condition; battles without human participants
/// are also automatically resolved. Visible auto-fight is a separate context.
DLL_LINKAGE bool automaticBattle(bool humanParticipant, bool replayAllowed,
	bool quickCombat, bool battleOnly, bool forceQuickCombat);

/// Controllers named on the command line of one headless run.
struct CommandLineControllers
{
	std::vector<std::string> adventure; ///< `--ai`, in player color order starting with red
	std::vector<std::string> battle; ///< `--battle-ai`, in player color order starting with red
	std::optional<std::string> neutralBattle; ///< `--neutral-battle-ai`
};

/// Replaces the override channel in the `session` node with exactly this request,
/// so nothing read from a settings file survives. Returns a message naming the
/// first unavailable or unsupported controller; the channel is then left empty.
DLL_LINKAGE std::optional<std::string> setCommandLineControllers(JsonNode & session,
	const CommandLineControllers & requested);

/// Explicit command-line controller for this seat, if one was given. `config` is
/// the settings root. Battle overrides accept PlayerColor::NEUTRAL.
DLL_LINKAGE std::optional<std::string> commandLineAdventureAI(const JsonNode & config, PlayerColor color);
DLL_LINKAGE std::optional<std::string> commandLineBattleAI(const JsonNode & config, PlayerColor color);

/// Resolved factory names: the command-line override, otherwise New Horizons.
DLL_LINKAGE std::string adventureAIName(const JsonNode & config, PlayerColor color);
DLL_LINKAGE std::string battleAIName(const JsonNode & config, PlayerColor color);
}
