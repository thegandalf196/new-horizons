/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "LentPerks.h"

#include "NewHorizonsPerkRules.h"
#include "../../bonuses/BonusParameters.h"
#include "../../bonuses/BonusSelector.h"
#include "../../constants/NumericConstants.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../mapObjects/ItemDay.h"
#include "../../nativeRules/PreparedPilotRules.h"

namespace newHorizonsLentPerks
{
namespace
{
/// Only perks that act in battle and that the rules ask for at that moment.
constexpr std::array CHOICES = {
	"offense.shockAssault", "armorer.pavise", "spellcraft.concentration", "spellcraft.arcaneFocus", "battlecraft.reserve",
	"archery.skirmisher", "archery.counterfire", "archery.pointBlankShot", "battlecraft.entrench", "battlecraft.tactics", "battlecraft.overwatch",
	"offense.executioner", "offense.pursuit", "warcasting.spellward", "warcasting.battleFocus", "warcasting.arcaneValor", "warcasting.spellshock",
	"discipline.inspirationalLeader", "discipline.steadfast", "discipline.rally", "spellcraft.spellPenetration", "spellcraft.crossSchoolFormula",
	"havocMagic.pyromancer", "havocMagic.stormcaller", "havocMagic.cryomancer", "lightMagic.healer", "lightMagic.benediction", "lightMagic.guardian",
	"natureMagic.beastcaller", "natureMagic.venomancer", "natureMagic.rootcaller", "natureMagic.herbalist",
	"shadowMagic.bloodDrinker", "shadowMagic.painweaver", "shadowMagic.malediction", "shadowMagic.witheringTouch",
	"sorceryMagic.temporalist", "sorceryMagic.twinArrow", "sorceryMagic.matterShaper", "chaosMagic.blinkmaster",
	"luck.secondChance", "luck.luckyAim", "armorer.shieldMaster", "armorer.countercharge", "archery.targetCaller"
};

const CSelector & fromItem()
{
	static const CSelector result = Selector::type()(BonusType::LENT_PERK_CHOICE).And(Selector::sourceTypeSel(BonusSource::OTHER).Not());
	return result;
}

/// Calls the visitor with the bonus of every perk that is lent now, until it returns true.
template<typename Visitor>
bool anyLent(const CGHeroInstance & hero, const Visitor & visitor)
{
	if(!hero.mayHaveBonusType(BonusType::LENT_PERK))
		return false;
	const TConstBonusListPtr lent = hero.getBonusesOfType(BonusType::LENT_PERK);
	for(const auto & bonus : *lent)
	{
		if(bonus->source == BonusSource::OTHER && !hero.hasBonus(fromItem()))
			continue;
		if(bonus->source == BonusSource::ARTIFACT && bonus->parameters && bonus->parameters->toNumber() == 1
			&& newHorizonsItemDay::beginsTomorrow(hero, bonus->sid.as<ArtifactID>()))
			continue;
		if(visitor(*bonus))
			return true;
	}
	return false;
}

std::string skillOf(const std::string & perkId)
{
	return perkId.substr(0, perkId.find('.'));
}
}

bool lends(const CGHeroInstance & hero, const newHorizonsHeroes::PerkId & perk)
{
	return anyLent(hero, [&hero, &perk](const Bonus & lent) { return hero.getPerkId(skillOf(lent.stacking), lent.stacking) == perk; });
}

bool lends(const CGHeroInstance & hero, const std::string & perkId)
{
	return anyLent(hero, [&perkId](const Bonus & lent) { return lent.stacking == perkId; });
}

std::vector<std::string> workingOf(const CGHeroInstance & hero, const std::string & skillId)
{
	std::vector<std::string> result;
	anyLent(hero, [&](const Bonus & lent)
	{
		const std::string & perkId = lent.stacking;
		if(skillOf(perkId) == skillId && hero.hasActivePerk(skillId, perkId)
			&& !hero.getPerkState().hasSelection(skillId, perkId) && !vstd::contains(result, perkId))
			result.push_back(perkId);
		return false;
	});
	return result;
}

int bonusValue(const CGHeroInstance & hero, BonusType type, const BonusSubtypeID & subtype)
{
	const auto * prepared = hero.getPreparedPilotPerks();
	if(!prepared)
		return 0;
	std::set<std::string> lentPerks;
	anyLent(hero, [&](const Bonus & lent)
	{
		const std::string skillId = skillOf(lent.stacking);
		if(hero.hasActivePerk(skillId, lent.stacking) && !hero.getPerkState().hasSelection(skillId, lent.stacking))
			lentPerks.insert(lent.stacking);
		return false;
	});
	int result = 0;
	for(const auto & perkId : lentPerks)
		for(const auto & bonus : prepared->perkBonuses(perkId))
			if(bonus->type == type && bonus->subtype == subtype)
				result += bonus->val;
	return result;
}

ArtifactID lendingItem(const CGHeroInstance & hero, const std::string & perkId)
{
	ArtifactID result = ArtifactID::NONE;
	anyLent(hero, [&](const Bonus & lent)
	{
		if(lent.stacking != perkId)
			return false;
		result = lent.source == BonusSource::ARTIFACT ? lent.sid.as<ArtifactID>() : choosingItem(hero);
		return true;
	});
	return result;
}

bool mayChoose(const CGHeroInstance & hero)
{
	static const CSelector spent = Selector::type()(BonusType::LENT_PERK_CHOICE).And(Selector::sourceTypeSel(BonusSource::OTHER));
	return hero.mayHaveBonusType(BonusType::LENT_PERK_CHOICE) && hero.hasBonus(fromItem()) && !hero.hasBonus(spent);
}

std::vector<newHorizonsHeroes::PerkSelection> choices(const CGHeroInstance & hero)
{
	std::vector<newHorizonsHeroes::PerkSelection> result;
	if(!mayChoose(hero))
		return result;
	for(const std::string name : CHOICES)
	{
		const std::string perkId = "new-horizons:" + name;
		const std::string skillId = skillOf(perkId);
		if(hero.getPerkSkillRank(skillId) == MasteryLevel::EXPERT && hero.getPerkId(skillId, perkId)
			&& !hero.getPerkState().hasSelection(skillId, perkId) && !lends(hero, perkId))
			result.push_back({skillId, perkId});
	}
	return result;
}

bool isChoice(const CGHeroInstance & hero, const std::string & perkId)
{
	return std::ranges::any_of(choices(hero), [&perkId](const auto & choice) { return choice.perkId == perkId; });
}

ArtifactID choosingItem(const CGHeroInstance & hero)
{
	const auto item = hero.getFirstBonus(fromItem());
	return item && item->source == BonusSource::ARTIFACT ? item->sid.as<ArtifactID>() : ArtifactID(ArtifactID::NONE);
}

BonusSourceID chosenSource()
{
	return BonusSourceID(BonusCustomSource::lentPerk);
}

Bonus chosenPerk(const std::string & perkId)
{
	Bonus result(BonusDuration::PERMANENT, BonusType::LENT_PERK, BonusSource::OTHER, 1, chosenSource());
	result.stacking = perkId;
	return result;
}

Bonus choiceSpent()
{
	return Bonus(BonusDuration::ONE_WEEK, BonusType::LENT_PERK_CHOICE, BonusSource::OTHER, 0, BonusSourceID());
}
}
