/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleSide.h"

class CBattleInfoCallback;
enum class HeroCommand : int8_t;

/// The stance that a computer player's army takes into a battle.
namespace openingStance
{
/// Weighs what each stance gives and costs this army against the other one, by the shots, the melee
/// attacks and the hero spells of both. Reads the armies, so it may be asked before the battle runs. Equal stances leave the first of heroCommands::STANCES.
/// NONE for a side without a hero or under rules without stances.
DLL_LINKAGE HeroCommand choose(const CBattleInfoCallback & battle, BattleSide side);
}
