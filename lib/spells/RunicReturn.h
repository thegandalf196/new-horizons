/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"

namespace battle { class Unit; }
namespace spells { class Mechanics; }
namespace nativeEvents { struct Context; }

/// The Runic return under the Resistance rules (Ufretin's Dwarves): a stack
/// with NATIVE_RESISTANCE_REFLECTION returns the hostile spell damage its
/// Magic Resistance kept out to the nearest enemy stack. The return is
/// magical damage of origin REFLECTED: the receiver's Magic Resistance reduces
/// it, a receiver the cast itself could not hurt (immunity or Spell Grounding)
/// takes none of it, and it is never returned again.
/// A grounded hit returns nothing. Without the Resistance rules nothing is returned.
namespace newHorizonsRunicReturn
{
struct Pending
{
	uint32_t receiver = 0;
	int64_t amount = 0;
};

/// What the bearer will return for this hit of the cast, decided before the
/// hit lands; `dealt` is the damage the cast deals to the bearer. Empty when
/// nothing is returned.
DLL_LINKAGE std::optional<Pending> prepare(const spells::Mechanics & cast, const battle::Unit & bearer, int64_t dealt);
/// The receiver's share after its own defences, as it will be dealt.
DLL_LINKAGE int64_t defended(const spells::Mechanics & cast, const battle::Unit & receiver, int64_t amount);
/// Deals a prepared return through the server and writes its log line.
DLL_LINKAGE void deal(const nativeEvents::Context & context, const spells::Mechanics & cast,
	const battle::Unit & bearer, const Pending & pending);
}
