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

/// The two difficulty choices of the new-game screen: what is remembered, and what the help says.
namespace lobbyDifficulty
{
struct Choices
{
	EComputerPlay play = difficultyChoices::DEFAULT_PLAY;
	EStartingResources resources = difficultyChoices::DEFAULT_RESOURCES;

	bool operator==(const Choices & other) const = default;
};

/// The last choices, from settings["general"]. A player who last chose the single difficulty of
/// earlier versions keeps its resources, against a computer that plays as fully as it did then.
Choices remembered(const JsonNode & general);

/// Popup texts. The computer's play has no differences yet, so its help promises none; the final
/// texts wait under vcmi.lobby.computerPlay.<piece>.help.
std::string help(EComputerPlay choice, const ITranslator & translator);
std::string help(EStartingResources choice, const difficultyChoices::Allowance & allowance, const ITranslator & translator);
std::string name(EComputerPlay choice, const ITranslator & translator);
std::string name(EStartingResources choice, const ITranslator & translator);

/// Sends `--computer-play` and `--starting-resources` to the host and waits until it admits them.
void applyCommandLineRequest();
}
