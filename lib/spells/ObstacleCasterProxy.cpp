/*
 * ObstacleCasterProxy.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "ObstacleCasterProxy.h"

#include "NewHorizonsMagic.h"

namespace spells
{

ObstacleCasterProxy::ObstacleCasterProxy(PlayerColor owner_, const Caster * hero_, const SpellCreatedObstacle & obs_):
	SilentCaster(owner_, hero_),
	obs(obs_)
{
}

const SpellCreatedObstacle & ObstacleCasterProxy::sourceObstacle() const noexcept
{
	return obs;
}

const Caster * ObstacleCasterProxy::delegatedCaster() const noexcept
{
	return actualCaster;
}

int32_t ObstacleCasterProxy::getSpellSchoolLevel(const Spell * spell, SpellSchool * outSelectedSchool) const
{
	return obs.spellLevel;
}

int32_t ObstacleCasterProxy::getEffectLevel(const Spell * spell) const
{
	return obs.spellLevel;
}

int64_t ObstacleCasterProxy::getSpellBonus(const Spell * spell, int64_t base, const battle::Unit * affectedStack) const
{
	// Canonical New Horizons Land Mine stores its already-evaluated direct
	// damage in the obstacle descriptor. getEffectValue() supplies that raw
	// snapshot; preserve the base passed here so target reductions,
	// vulnerabilities and invincibility already applied by adjustRawDamage()
	// are not overwritten and the original hero bonus is not applied twice.
	// The explicit serialized marker distinguishes this exact snapshot from the
	// legacy minimal-damage floor, preserving ordinary Land Mine behavior.
	if((newHorizonsMagic::isLandMine(SpellID(obs.ID))
		|| newHorizonsMagic::isFireWall(SpellID(obs.ID))) && obs.damageSnapshot)
		return base;

	const int64_t damage = std::max<int64_t>(actualCaster ? actualCaster->getSpellBonus(spell, base, affectedStack) : base, obs.minimalDamage);
	if(obs.obstacleType == CObstacleInstance::MOAT && affectedStack && affectedStack->hasBonusOfType(BonusType::FORTIFICATION_DAMAGE_RECEIVED))
		return damage * std::max(0, 100 + affectedStack->valOfBonuses(BonusType::FORTIFICATION_DAMAGE_RECEIVED)) / 100;
	return damage;
}

int32_t ObstacleCasterProxy::getEffectPowerDivisor(const Spell * spell) const
{
	return obs.casterPowerDivisor;
}

int32_t ObstacleCasterProxy::getEffectPower(const Spell * spell) const
{
	return obs.casterSpellPower;
}

int32_t ObstacleCasterProxy::getEnchantPower(const Spell * spell) const
{
	return obs.casterSpellPower / obs.casterPowerDivisor;
}

int64_t ObstacleCasterProxy::getEffectValue(const Spell * spell) const
{
	if((newHorizonsMagic::isLandMine(SpellID(obs.ID))
		|| newHorizonsMagic::isFireWall(SpellID(obs.ID))) && obs.damageSnapshot)
		return obs.minimalDamage;

	if(actualCaster)
		return std::max(static_cast<int64_t>(obs.minimalDamage), actualCaster->getEffectValue(spell));
	else
		return obs.minimalDamage;
}

int64_t ObstacleCasterProxy::getEffectRange(const Spell * spell) const
{
	if(actualCaster)
		actualCaster->getEffectRange(spell);

	return 0;
}

const JsonNode & ObstacleCasterProxy::getCapturedMdrPenetration() const
{
	return obs.capturedMdrPenetration;
}

int32_t SilentCaster::manaLimit() const
{
	return 0;
}

SilentCaster::SilentCaster(PlayerColor owner_, const Caster * hero_):
	ProxyCaster(hero_),
	owner(std::move(owner_))
{
}

std::string SilentCaster::getCasterNameTextID() const
{
	logGlobal->debug("Unexpected call to SilentCaster::getCasterNameTextID");
	return "UNKNOWN";
}

void SilentCaster::getCastDescription(const Spell * spell, const battle::Units & attacked, MetaString & text) const
{
		//do nothing
}

void SilentCaster::spendMana(ServerCallback * server, const int spellCost) const
{
		//do nothing
}

PlayerColor SilentCaster::getCasterOwner() const
{
	if(actualCaster)
		return actualCaster->getCasterOwner();

	return owner;
}

}
