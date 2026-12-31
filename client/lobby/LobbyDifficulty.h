/*
 * LobbyDifficulty.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/DifficultyChoices.h"

class ITranslator;
class JsonNode;

/// The difficulty choices of the new-game screen: what is remembered, and what the help says.
namespace lobbyDifficulty
{
/// The last choices, from settings["general"]. A player who last chose the single difficulty of
/// earlier versions keeps its resources, against a computer that plays as fully as it did then.
difficultyChoices::Choices remembered(const JsonNode & general);

/// Popup texts. The computer's play has no differences yet, so its help promises none; the final
/// texts wait under vcmi.lobby.computerPlay.<piece>.help.
std::string help(EComputerPlay choice, const ITranslator & translator);
std::string playHelp(const ITranslator & translator);
/// What the choice does, what the chosen step gives if one is known, and what every step gives.
std::string help(EResourceOwner owner, std::optional<EStartingResources> chosen, const ITranslator & translator);
std::string title(EResourceOwner owner, const ITranslator & translator);
/// Stands for the step of the computer in a match from before the choice.
std::string asSaved(const ITranslator & translator);
std::string name(EComputerPlay choice, const ITranslator & translator);
std::string name(EStartingResources choice, const ITranslator & translator);

/// Sends `--computer-play`, `--starting-resources` and `--computer-starting-resources` to the host and waits until it admits them.
void applyCommandLineRequest();
}
