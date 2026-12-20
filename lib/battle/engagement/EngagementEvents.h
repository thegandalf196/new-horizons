/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"
#include "../../constants/Enumerations.h"

VCMI_LIB_NAMESPACE_BEGIN

struct Bonus;

/// The attack-event reactions makeAttack collects before a blow lands and runs once it has,
/// after the spells cast after the attack: those the walk follows, and how to tell the others.
namespace battle::engagement::events
{
enum class Kind : uint8_t
{
	LIFE_DRAIN, ///< heals and raises the attacker by a part of the damage its blow dealt
	FIRE_SHIELD, ///< burns a melee attacker standing beside the struck bearer
	DEATH_STARE, ///< kills creatures of the attacker's target outright
	VAMPIRISM ///< heals the attacker, without raising, by a part of the damage its blow dealt
};

/// One reaction a unit holds: what runs, when (the lowest priority first), and the bonus that
/// carries its parameters.
struct Held
{
	Kind kind = Kind::LIFE_DRAIN;
	int priority = 0;
	std::shared_ptr<const Bonus> bonus;
};

/// The reactions of `unit` to `event` that the walk follows, in the order the unit holds them.
std::vector<Held> held(const CBattleInfoCallback & battle, const Unit & unit, CombatEventType event);

/// What a unit does when it attacks or is attacked, as far as the walk follows it.
struct Survey
{
	bool followed = false; ///< holds a reaction the walk follows
	std::string unfollowed; ///< names a reaction the walk does not follow; empty: none
};
Survey survey(const CBattleInfoCallback & battle, const Unit & unit);
}

VCMI_LIB_NAMESPACE_END
