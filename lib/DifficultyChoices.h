/*
 * DifficultyChoices.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "ResourceSet.h"

#include <cstdint>
#include <optional>
#include <string>

/// How well the computer plays: the chess piece. Map objects, events and quests limited to
/// certain difficulties follow it as well. The values are those of StartInfo::difficulty.
enum class EComputerPlay : uint8_t
{
	PAWN,
	KNIGHT,
	ROOK,
	QUEEN,
	KING,
	COUNT
};

/// What players start with. It is chosen twice: for the human players, and for the computer players.
enum class EStartingResources : uint8_t
{
	LAVISH,
	AMPLE,
	FAIR,
	MEAGRE,
	NONE,
	COUNT
};

/// Whom a choice of starting resources concerns.
enum class EResourceOwner : uint8_t
{
	HUMAN,
	COMPUTER
};

/// The three independent parts of the difficulty of a match. A campaign scenario, and a game saved
/// before the choice was split, has one level from 0 to 4 that stands for all of them.
namespace difficultyChoices
{
constexpr EComputerPlay DEFAULT_PLAY = EComputerPlay::KING;
constexpr EStartingResources DEFAULT_RESOURCES = EStartingResources::AMPLE;
constexpr EStartingResources DEFAULT_COMPUTER_RESOURCES = EStartingResources::MEAGRE;

/// Out-of-range numbers become the nearest choice.
DLL_LINKAGE EComputerPlay computerPlay(int number);
DLL_LINKAGE EStartingResources startingResources(int number);

/// Lower-case names: pawn..king and lavish..none.
DLL_LINKAGE const std::string & key(EComputerPlay choice);
DLL_LINKAGE const std::string & key(EStartingResources choice);
DLL_LINKAGE std::optional<EComputerPlay> computerPlayFromKey(const std::string & key);
DLL_LINKAGE std::optional<EStartingResources> startingResourcesFromKey(const std::string & key);

/// Name of the step's rows in config/difficulty.json. They keep the names of the chess pieces, which mods use.
DLL_LINKAGE const std::string & configRow(EStartingResources choice);
/// The row of resources.weeklyBonusesAI for every computer player, whatever is chosen.
DLL_LINKAGE const std::string & computerIncomeRow();

struct DLL_LINKAGE Choices
{
	EComputerPlay play = DEFAULT_PLAY;
	EStartingResources human = DEFAULT_RESOURCES;
	EStartingResources computer = DEFAULT_COMPUTER_RESOURCES;

	bool operator==(const Choices & other) const = default;
};

/// The piece and the human step of that number. Computer players start with Meagre on every level:
/// they had 5000 to 10000 Gold.
DLL_LINKAGE Choices ofLevel(int level);

/// The average of the piece and the human step, plus 10 points for each step that the computer
/// starts above Meagre, or minus 10 for None.
DLL_LINKAGE int ratingPercent(const Choices & choices);

/// What a player starts with on this step, human or computer.
DLL_LINKAGE ResourceSet startingAmounts(EStartingResources choice);
}
