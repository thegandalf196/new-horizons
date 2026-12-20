/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsMindtap.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/PacksForClient.h"
#include <vcmi/ServerCallback.h>
namespace newHorizonsMindtap
{
void apply(ServerCallback & server, const CBattleInfoCallback & battle,
	BattleSide originalCasterSide, SpellID spell, int paidMana)
{
	if(paidMana <= 0 || !battle.getBattle()
		|| (originalCasterSide != BattleSide::ATTACKER && originalCasterSide != BattleSide::DEFENDER))
		return;
	const auto * recipient = battle.getBattle()->getSideHero(battle.otherSide(originalCasterSide));
	const int permille = newHorizonsHeroes::mindtapManaPermille(recipient);
	if(permille <= 0 || !recipient || !recipient->spellbookContainsSpell(spell)) return;
	const int amount = static_cast<int>(static_cast<int64_t>(paidMana) * permille / 1000);
	if(amount <= 0) return;
	SetMana packet(recipient->id, SetMana::Operation::RESTORE_NORMAL, amount);
	server.apply(packet);
}
}
