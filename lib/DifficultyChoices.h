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

/// What everyone starts with, and what the computer earns on top of its income.
enum class EStartingResources : uint8_t
{
	LAVISH,
	AMPLE,
	FAIR,
	MEAGRE,
	NONE,
	COUNT
};

/// The two independent parts of the difficulty of a match. A campaign scenario, and a game saved
/// before the choice was split, has one level from 0 to 4 that stands for both.
namespace difficultyChoices
{
constexpr EComputerPlay DEFAULT_PLAY = EComputerPlay::KING;
constexpr EStartingResources DEFAULT_RESOURCES = EStartingResources::AMPLE;

/// Out-of-range numbers become the nearest choice.
DLL_LINKAGE EComputerPlay computerPlay(int number);
DLL_LINKAGE EStartingResources startingResources(int number);

/// Lower-case names: pawn..king and lavish..none.
DLL_LINKAGE const std::string & key(EComputerPlay choice);
DLL_LINKAGE const std::string & key(EStartingResources choice);
DLL_LINKAGE std::optional<EComputerPlay> computerPlayFromKey(const std::string & key);
DLL_LINKAGE std::optional<EStartingResources> startingResourcesFromKey(const std::string & key);

/// Name of the step's rows in config/difficulty.json and in resources.weeklyBonusesAI.
/// They keep the names of the chess pieces, which mods use.
DLL_LINKAGE const std::string & configRow(EStartingResources choice);

/// The average of what each choice is worth. Two choices of the same level give that level's old rating.
DLL_LINKAGE int ratingPercent(EComputerPlay play, EStartingResources resources);

/// What one step gives, as the new-game screen explains it.
struct DLL_LINKAGE Allowance
{
	ResourceSet human;
	ResourceSet computer;
	/// Percent of its Gold income that the computer gains or loses all game.
	int computerGoldIncome = 0;
	/// Wandering creatures act as if the player's heroes were better diplomats.
	bool creaturesRespectHuman = false;
};
DLL_LINKAGE Allowance allowance(EStartingResources choice);
}
