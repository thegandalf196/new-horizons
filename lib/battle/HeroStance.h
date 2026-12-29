/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

struct SideInBattle;
struct HeroOrderState;
class CGHeroInstance;

/// A side's stance: SideInBattle::stance names the one in force. The hero keeps it until choosing another.
/// Its working record for the round (positions, captured strength) is a HeroOrderState among the side's
/// Orders. BattleInfo::nextRound drops the record and makes a new one, so what strengthened the choice
/// itself, such as Warcasting or Battle Plan, lasts for the round of the choice.
namespace heroStance
{
/// Removes the round's record of the stance, if any.
void dropRecord(SideInBattle & side);
/// What strengthens every command of the hero, also a stance that only goes on: Heroic Spirit and the
/// passive Divine Mandate.
void captureLastingModifiers(HeroOrderState & order, const CGHeroInstance & hero, int heroMorale);
/// Throws if the saved stance and the side's records do not agree, or the rules have no such stance.
void validate(const SideInBattle & side, bool commandsEnabled);
}
