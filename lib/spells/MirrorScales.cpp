/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MirrorScales.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "NewHorizonsMetamagicOverflow.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../battle/resistance/ResistanceAttack.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"
#include "../networkPacks/SetStackEffect.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "../texts/MetaString.h"
#include <vcmi/ServerCallback.h>

namespace newHorizonsMirrorScales
{
namespace
{
bool carries(const battle::Unit & unit, const char * marker)
{
	const auto markers = unit.getBonuses(Selector::type()(BonusType::NONE));
	return std::any_of(markers->begin(), markers->end(), [marker](const auto & bonus) { return bonus->stacking == marker; });
}

bool hasOwnScales(const battle::Unit & unit)
{
	static const CSelector own = Selector::type()(BonusType::MAGIC_MIRROR)
		.And(CSelector([](const Bonus * bonus) { return bonus->source != BonusSource::ARTIFACT; }));
	return unit.mayHaveBonusType(BonusType::MAGIC_MIRROR) && unit.valOfBonuses(own) > 0;
}
}

bool ready(const battle::Unit & bearer)
{
	return hasOwnScales(bearer) && !carries(bearer, SPENT_MARKER);
}

bool mayTurn(const CBattleInfoCallback & battle, const battle::Unit & bearer)
{
	return hasOwnScales(bearer) || itemReady(battle, bearer);
}

bool itemReady(const CBattleInfoCallback & battle, const battle::Unit & bearer)
{
	static const CSelector lent = Selector::type()(BonusType::MAGIC_MIRROR).And(Selector::sourceTypeSel(BonusSource::ARTIFACT));
	if(!bearer.mayHaveBonusType(BonusType::MAGIC_MIRROR) || !bearer.hasBonus(lent))
		return false;
	return battle.battleGetUnitsIf([&bearer](const battle::Unit * unit)
	{
		return unit->unitSide() == bearer.unitSide() && carries(*unit, ITEM_SPENT_MARKER);
	}).empty();
}

const battle::Unit * nearestEnemy(const CBattleInfoCallback & battle, const battle::Unit & bearer)
{
	const auto owner = battle.battleGetOwner(&bearer);
	std::vector<newHorizonsMetamagic::OverflowCandidate> pool;
	for(const auto * unit : battle.battleGetAllUnits(false))
		if(unit)
			pool.push_back({unit->unitId(), unit->getHexes(), unit->alive() && !unit->isGhost()
				&& unit->isValidTarget(false) && !unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
				&& battle.battleGetOwner(unit) != PlayerColor::CANNOT_DETERMINE
				&& battle.battleGetOwner(unit) != owner});
	const auto selected = newHorizonsMetamagic::nearestOverflowEnemy(bearer.unitId(), bearer.getHexes(), pool);
	return selected ? battle.battleGetUnitByID(*selected) : nullptr;
}

const battle::Unit * turnedTo(const spells::Mechanics & cast, const battle::Unit & target)
{
	const auto * battle = cast.battle();
	const auto * state = battle ? battle->getBattle() : nullptr;
	const auto * spell = dynamic_cast<const CSpell *>(cast.getSpell());
	if(!state || !spell || !resistance::rulesActive(state->getMagicRules()))
		return nullptr;
	// Only an original hero cast: a turned spell is never turned again. Storm of Daggers
	// picks its stacks from the whole field, so it is an area spell even with one of them.
	if(!cast.isGenuineHeroCast() || !cast.isNegativeSpell() || cast.isMassive() || cast.isNewHorizonsStormOfDaggers()
		|| spell->getJsonKey() == "new-horizons:forceLance"
		|| spell->getLevelInfo(cast.getRangeLevel()).range != std::vector<int>{0})
		return nullptr;
	if(battle->battleGetOwner(&target) == cast.getCasterColor() || (!ready(target) && !itemReady(*battle, target)))
		return nullptr;
	return nearestEnemy(*battle, target);
}

void spend(ServerCallback & server, const CBattleInfoCallback & battle, const battle::Unit & bearer)
{
	// Nonmagical OTHER metadata: no dispel or cleanse removes it. The value 2 sets it
	// apart from the Disrupted Supply (1) and Unshakable Faith (3) markers and from that of an item (4), because
	// effect removal does not compare `stacking`.
	const bool own = ready(bearer);
	Bonus marker(BonusDuration::ONE_BATTLE, BonusType::NONE, BonusSource::OTHER, own ? 2 : 4, BonusSourceID());
	marker.stacking = own ? SPENT_MARKER : ITEM_SPENT_MARKER;
	SetStackEffect spent;
	spent.battleID = battle.getBattle()->getBattleID();
	spent.toUpdate.emplace_back(bearer.unitId(), std::vector<Bonus>{marker});
	server.apply(spent);
}

MetaString turnedLine(const battle::Unit & bearer, const battle::Unit & receiver, const CSpell & spell)
{
	MetaString line;
	// A stack uses its own scales first, so this marker means that the item has turned this spell.
	line.appendRawString(carries(bearer, ITEM_SPENT_MARKER)
		? "Before the %s, a shield like still water turns %s onto the %s."
		: "The Mirror Scales of the %s turn %s onto the %s.");
	bearer.addNameReplacement(line, bearer.getCount());
	line.replaceName(spell.getId());
	receiver.addNameReplacement(line, receiver.getCount());
	return line;
}

void announce(ServerCallback & server, const CBattleInfoCallback & battle, const battle::Unit & bearer,
	const battle::Unit & receiver, const CSpell & spell)
{
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	message.lines.push_back(turnedLine(bearer, receiver, spell));
	server.apply(message);
}
}
