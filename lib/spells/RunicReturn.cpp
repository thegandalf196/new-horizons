/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RunicReturn.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "MagicHitForCast.h"
#include "MirrorScales.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/NewHorizonsPassiveSpecialties.h"
#include "../battle/Unit.h"
#include "../battle/resistance/ResistanceAttack.h"
#include "../combatScripts/nativeEvents/NativeEventCommon.h"
#include "../texts/MetaString.h"

namespace newHorizonsRunicReturn
{
namespace
{
const CSpell * magicalSpellOf(const spells::Mechanics & cast)
{
	const auto * spell = dynamic_cast<const CSpell *>(cast.getSpell());
	return spell && spell->isMagical() ? spell : nullptr;
}

/// The same cast aimed at the receiver would deal it nothing: an immunity to the
/// spell, to its level or to magical damage, or Spell Grounding.
bool immuneTo(const spells::Mechanics & cast, const CBattleInfoCallback & battle, const CSpell & spell,
	const battle::Unit & receiver)
{
	if(!cast.isReceptive(&receiver) || newHorizonsPassiveSpecialties::magicalDamageImmune(receiver))
		return true;
	const auto direct = resistance::magicHitFor(battle, spell, cast, receiver);
	return direct && direct->grounded;
}
}

std::optional<Pending> prepare(const spells::Mechanics & cast, const battle::Unit & bearer, int64_t dealt)
{
	const auto * battle = cast.battle();
	const auto * state = battle ? battle->getBattle() : nullptr;
	if(dealt <= 0 || !state || !resistance::rulesActive(state->getMagicRules()) || !magicalSpellOf(cast)
		|| cast.isRunicReflectionShare() || bearer.valOfBonuses(BonusType::NATIVE_RESISTANCE_REFLECTION) <= 0)
		return std::nullopt;
	// Only what an enemy's spell does to the bearer comes back.
	if(battle->battleGetOwner(&bearer) == battle->sideToPlayer(cast.getEffectCasterSide()))
		return std::nullopt;
	const auto prevented = cast.magicResistancePreventedDamage(&bearer);
	if(prevented <= 0)
		return std::nullopt;
	// A later share of the cast (a chain's next jump) returns the same share of what was kept out.
	const auto whole = cast.adjustEffectValue(&bearer);
	const auto amount = whole > 0 && whole != dealt
		? static_cast<int64_t>(static_cast<double>(prevented) * static_cast<double>(dealt) / static_cast<double>(whole))
		: prevented;
	const auto * receiver = newHorizonsMirrorScales::nearestEnemy(*battle, bearer);
	if(amount <= 0 || !receiver)
		return std::nullopt;
	return Pending{receiver->unitId(), amount};
}

int64_t defended(const spells::Mechanics & cast, const battle::Unit & receiver, int64_t amount)
{
	const auto * spell = magicalSpellOf(cast);
	const auto * battle = cast.battle();
	if(!spell || !battle || amount <= 0 || immuneTo(cast, *battle, *spell, receiver))
		return 0;
	auto hit = resistance::magicHitForReturn(*battle, *spell, receiver);
	return spell->adjustRawDamage(nullptr, &receiver, amount, 0, 0, 100, false, false, false, 0, {}, hit ? &*hit : nullptr);
}

void deal(const nativeEvents::Context & context, const spells::Mechanics & cast,
	const battle::Unit & bearer, const Pending & pending)
{
	const auto * receiver = context.battle.battleGetUnitByID(pending.receiver);
	if(!receiver || !receiver->alive())
		return;
	const auto amount = defended(cast, *receiver, pending.amount);
	if(amount <= 0)
		return;
	const auto name = nativeEvents::creatureName(receiver, receiver->getCount());
	const auto result = nativeEvents::damage(context, *receiver, amount, nullptr, true, nullptr, false, true);
	MetaString message;
	message.appendTextID("new-horizons.combat.runicEndurance.returned");
	message.replaceTextID(nativeEvents::creatureName(&bearer, bearer.getCount() == 1 ? 1 : 2));
	message.replaceNumber(result.first);
	message.replaceTextID(name);
	nativeEvents::log(context, message);
	nativeEvents::perish(context, receiver, result.second);
}
}
