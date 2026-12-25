/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemEffects.h"

#include "BonusSelector.h"
#include "CBonusSystemNode.h"
#include "../CBonusTypeHandler.h"
#include "../GameLibrary.h"
#include "../entities/artifact/CArtifact.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../spells/CSpellHandler.h"
#include "../spells/CreatureSpellElements.h"
#include "../texts/CGeneralTextHandler.h"

namespace itemEffects
{
namespace
{
bool isRangedEffect(const Bonus & bonus)
{
	return bonus.effectRange == BonusLimitEffect::ONLY_DISTANCE_FIGHT
		|| bonus.type == BonusType::SHOTS || bonus.type == BonusType::SHOOTING_RANGE
		|| bonus.type == BonusType::FREE_SHOOTING
		|| bonus.type == BonusType::NO_DISTANCE_PENALTY || bonus.type == BonusType::NO_WALL_PENALTY
		|| ((bonus.type == BonusType::PERCENTAGE_DAMAGE_BOOST || bonus.type == BonusType::WAIT_ATTACK_DAMAGE)
			&& bonus.subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeRanged));
}

bool canUse(const IBonusBearer & creature, const Bonus & bonus)
{
	if(isRangedEffect(bonus))
		return creature.hasBonusOfType(BonusType::SHOOTER);
	if(bonus.type == BonusType::ELEMENTAL_SPELL_DAMAGE)
		return spells::castsDamageOfElement(creature, static_cast<SpellDamageElement>(bonus.subtype.getNum()));
	if(bonus.type == BonusType::RESISTANCE_PENETRATION)
		return creature.hasBonusOfType(BonusType::MAGIC_SHOT) || creature.hasBonusOfType(BonusType::SPELLCASTER);
	if(bonus.type == BonusType::MORALE)
		return !creature.hasBonusOfType(BonusType::UNDEAD) && !creature.hasBonusOfType(BonusType::NON_LIVING)
			&& !creature.hasBonusOfType(BonusType::MECHANICAL);
	return true;
}

std::string describe(const Bonus & bonus)
{
	auto text = LIBRARY->bth->itemEffectToString(bonus);
	if(bonus.effectRange != BonusLimitEffect::NO_LIMIT)
		text += " " + LIBRARY->generaltexth->translate(bonus.effectRange == BonusLimitEffect::ONLY_MELEE_FIGHT
			? "new-horizons.itemEffect.meleeOnly" : "new-horizons.itemEffect.rangedOnly");
	return text;
}

/// Effects that wait for the creature to Defend; none for a creature that Defends already.
std::vector<std::shared_ptr<const Bonus>> addedByDefending(const IBonusBearer & creature, const CSelector & selector, const BonusList & present)
{
	std::vector<std::shared_ptr<const Bonus>> result;
	const auto * node = dynamic_cast<const CBonusSystemNode *>(&creature);
	if(!node)
		return result;
	const auto stance = std::make_shared<Bonus>(BonusDuration::STACK_GETS_TURN, BonusType::UNIT_DEFENDING,
		BonusSource::OTHER, 0, BonusSourceID());
	for(const auto bonuses = node->getBonusesSupposing(stance, selector); const auto & bonus : *bonuses)
	{
		// Compared by content: an updater makes a new bonus for every question.
		const bool known = std::any_of(present.begin(), present.end(), [&bonus](const auto & other)
		{
			return other->sid == bonus->sid && other->type == bonus->type && other->subtype == bonus->subtype
				&& other->val == bonus->val && other->effectRange == bonus->effectRange;
		});
		if(!known)
			result.push_back(bonus);
	}
	return result;
}
}

namespace
{
/// Lists the Initiative that one artifact gives as one number. It comes in up to three parts:
/// flat points, points on the creature's own Initiative, and Speed where Initiative derives from it.
void joinInitiative(const IBonusBearer & creature, std::vector<std::shared_ptr<const Bonus>> & bonuses)
{
	const bool ownInitiative = creature.hasBonus(Selector::type()(BonusType::STACKS_INITIATIVE_BASE)
		.And(Selector::sourceTypeSel(BonusSource::CREATURE_ABILITY)));
	const auto isInitiative = [](const auto & bonus)
	{
		return bonus->type == BonusType::STACKS_INITIATIVE_BASE || bonus->type == BonusType::STACKS_INITIATIVE_FLAT;
	};
	int total = 0;
	std::shared_ptr<const Bonus> source;
	for(const auto & bonus : bonuses)
	{
		const bool fromSpeed = !ownInitiative && bonus->type == BonusType::STACKS_SPEED;
		if(!fromSpeed && !isInitiative(bonus))
			continue;
		if(bonus->valType != BonusValueType::BASE_NUMBER && bonus->valType != BonusValueType::ADDITIVE_VALUE)
			return; // a percentage or a limit is stated as it is
		total += bonus->val;
		source = bonus;
	}
	if(!source)
		return;
	std::erase_if(bonuses, isInitiative);
	auto joined = std::make_shared<Bonus>(*source);
	joined->type = BonusType::STACKS_INITIATIVE_FLAT;
	joined->val = total;
	bonuses.push_back(std::move(joined));
}
}

bool covers(const Bonus & bonus)
{
	return bonus.source == BonusSource::ARTIFACT && !LIBRARY->bth->itemEffectToString(bonus).empty();
}

std::vector<Entry> onCreature(const IBonusBearer & creature)
{
	static const CSelector fromArtifacts = Selector::sourceTypeSel(BonusSource::ARTIFACT);
	std::map<ArtifactID, std::vector<std::shared_ptr<const Bonus>>> byArtifact;
	const auto present = creature.getBonuses(fromArtifacts);
	for(const auto & bonus : *present)
		if(covers(*bonus) && canUse(creature, *bonus))
			byArtifact[bonus->sid.as<ArtifactID>()].push_back(bonus);
	const auto waiting = addedByDefending(creature, fromArtifacts, *present);
	for(const auto & bonus : waiting)
		if(covers(*bonus) && canUse(creature, *bonus))
			byArtifact[bonus->sid.as<ArtifactID>()].push_back(bonus);

	std::vector<Entry> result;
	for(auto & [artifact, bonuses] : byArtifact)
	{
		std::stable_sort(bonuses.begin(), bonuses.end(), [](const auto & left, const auto & right)
		{
			return std::make_pair(left->type, left->subtype.getNum()) < std::make_pair(right->type, right->subtype.getNum());
		});
		Entry entry{artifact, {}};
		joinInitiative(creature, bonuses);
		std::set<std::string> immunities;
		for(const auto & bonus : bonuses)
		{
			if(bonus->type == BonusType::SPELL_IMMUNITY)
				if(const auto * spell = bonus->subtype.as<SpellID>().toSpell())
				{
					const auto name = spell->getNameTranslated();
					if(immunities.empty())
						entry.text += (entry.text.empty() ? "" : "\n") + describe(*bonus);
					else if(!immunities.contains(name))
						entry.text += ", " + name;
					immunities.insert(name);
					continue;
				}
			entry.text += (entry.text.empty() ? "" : "\n") + describe(*bonus);
			if(std::ranges::find(waiting, bonus) != waiting.end())
				entry.text += " " + LIBRARY->generaltexth->translate("new-horizons.itemEffect.whileDefending");
		}
		result.push_back(std::move(entry));
	}
	return result;
}

std::string ownAttributeChange(const CGHeroInstance & hero, ArtifactID artifact)
{
	std::string result;
	for(const auto & share : artifact.toArtifact()->getExportedBonusList())
	{
		if(share->type != BonusType::PRIMARY_SKILL || share->valType != BonusValueType::PERCENT_TO_TARGET_TYPE)
			continue;
		const auto attribute = share->subtype.as<PrimarySkill>();
		int64_t change = 0;
		for(const auto own = hero.getBonuses(Selector::typeSubtype(BonusType::PRIMARY_SKILL, share->subtype)
			.And(Selector::sourceTypeSel(share->targetSourceType))); const auto & bonus : *own)
			if(bonus->valType != BonusValueType::PERCENT_TO_TARGET_TYPE)
				change += int64_t{bonus->val} * (100 + share->val) / 100 - bonus->val;
		result += (result.empty() ? "" : ", ") + std::string(change < 0 ? "-" : "+") + std::to_string(std::abs(change))
			+ " " + LIBRARY->generaltexth->translate("core.jktext", attribute.getNum() + 1); // the labels of the hero window
	}
	return result;
}
}
