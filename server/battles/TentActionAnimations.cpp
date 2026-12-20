/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentActionAnimations.h"
#include "../CGameHandler.h"
#include "../../lib/spells/CSpell.h"

namespace tentActions
{
namespace
{
void emitVisuals(CGameHandler & handler, BattleID battleID, const CSpell & spell,
	const std::vector<SpellAnimationItem> & visuals,
	const std::vector<BattleAnimationPlayed::Target> & targets, bool withSound)
{
	if(targets.empty())
		return;
	BattleAnimationPlayed pack;
	pack.battleID = battleID;
	pack.targets = targets;
	pack.deferred = false;
	pack.sound = withSound ? spell.getCastSound() : AudioPath();
	bool sent = false;
	for(const auto & visual : visuals)
	{
		if(visual.resourceName.empty())
			continue;
		pack.animation = visual.resourceName;
		pack.transparency = visual.transparency;
		handler.sendAndApply(pack);
		pack.sound = AudioPath();
		sent = true;
	}
	if(!sent && !pack.sound.empty())
		handler.sendAndApply(pack);
}
}

void playSpellAffect(CGameHandler & handler, BattleID battleID, SpellID spellId,
	const std::vector<BattleAnimationPlayed::Target> & targets, bool secondary, bool withSound)
{
	const auto * spell = spellId.toSpell();
	if(!spell)
		return;
	const auto & visuals = secondary ? spell->animationInfo.affectSecondary : spell->animationInfo.affect;
	emitVisuals(handler, battleID, *spell, visuals, targets, withSound);
}

void playSpellHitHex(CGameHandler & handler, BattleID battleID, SpellID spellId, const BattleHex & hex)
{
	const auto * spell = spellId.toSpell();
	if(!spell || !hex.isValid())
		return;
	emitVisuals(handler, battleID, *spell, spell->animationInfo.hit, {{-1, hex}}, true);
}

void playSpellSound(CGameHandler & handler, BattleID battleID, SpellID spellId)
{
	const auto * spell = spellId.toSpell();
	if(!spell || spell->getCastSound().empty())
		return;
	BattleAnimationPlayed pack;
	pack.battleID = battleID;
	pack.sound = spell->getCastSound();
	pack.deferred = false;
	handler.sendAndApply(pack);
}
}
