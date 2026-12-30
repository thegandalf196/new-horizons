/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../nativeRules/CompiledMetamagicRules.h"
#include "ISpellMechanics.h"
#include "CSpell.h"
#include "ObstacleCasterProxy.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsWisdom.h"
#include "NewHorizonsNaturesWrath.h"
#include "NewHorizonsMetamagicEffects.h"
#include "NewHorizonsMetamagicResolution.h"
#include "NewHorizonsMetamagicCore.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
namespace spells
{
JsonNode BaseMechanics::getCapturedMdrPenetration() const
{
	if(mode == Mode::PASSIVE)
		if(const auto * obstacle = dynamic_cast<const ObstacleCasterProxy *>(caster))
			return obstacle->getCapturedMdrPenetration();
	JsonNode result;
	const auto * hero = caster ? caster->getHeroCaster() : nullptr;
	const auto * metamagic = getMetamagicCastProfile();
	if(mode != Mode::HERO || !hero || !newHorizonsMagic::rulesActive(hero->getMagicRules()))
		return result;
	result["sourceHeroCasterId"].Integer() = hero->id.getNum();
	const auto friendly = newHorizonsMetamagic::friendlyDamagePercent(*this);
	if(friendly != 100) result["metamagicFriendlyDamagePercent"].Integer() = friendly;
	if(nativeRules::hasMetamagicPerk(hero, nativeRules::MetamagicPerk::SpellSculpting))
		result["spellSculpting"].Bool() = true;
	// Capture offensive faction output for delayed statuses as well as obstacles.
	// Absence remains the identity value and leaves unrelated spell packets intact.
	if(metamagic && metamagic->factionSpellDamageBonus > 0)
		result["factionSpellDamageBonusPercent"].Integer() = metamagic->factionSpellDamageBonus;
	// Placement spells can be neutral. Capture their uniform output independently
	// of penetration eligibility, before the existing hostile-only guard below.
	if(metamagic && (newHorizonsMagic::isLandMine(owner->getId()) || newHorizonsMagic::isFireWall(owner->getId())))
		result["effectivenessBonusPercent"].Integer() = newHorizonsMetamagic::targetFreeEffectivenessBonusPercent(metamagic);
	if(newHorizonsMagic::isLandMine(owner->getId()) || newHorizonsMagic::isFireWall(owner->getId()))
		if(const auto counted = scaleHeroLuckDamage(effectValueBonusPart()); counted > 0)
			result[newHorizonsSpellDamage::CAPTURED_COUNTED].Integer() = counted;
	if(!isNegativeSpell() && !newHorizonsNaturesWrath::enabled(*this))
		return result;
	const auto add = [&result](int percent)
	{
		result["penetrations"].Vector().emplace_back(percent);
	};
	if(const int wisdom = newHorizonsWisdom::archmagePenetrationPercent(hero, hero->getMagicRules(), owner->getId()))
		add(wisdom);
	if(hero->hasActivePerk(std::string(newHorizonsMagic::SPELLCRAFT_SKILL),
		"new-horizons:spellcraft.spellPenetration"))
		add(20);
	if(newHorizonsMagic::hasAnnihilatorPerk(hero, owner))
		add(20);
	// Overwhelming Formula is not captured: only the direct cast has it.
	return result;
}

}
