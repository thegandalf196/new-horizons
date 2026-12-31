/*
 * Reward.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "../entities/hero/NewHorizonsHoardedPower.h"
#include "../entities/hero/NewHorizonsDungeonAdventureSpecialties.h"
#include "Reward.h"
#include "../mapObjects/NewHorizonsEstatesPolicy.h"
#include "PrimaryAndExperienceReward.h"

#include "../mapObjects/CGHeroInstance.h"
#include "../GameLibrary.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/hero/CHeroHandler.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../mapping/CMapHeader.h"
#include "../spells/NewHorizonsMagic.h"
#include "../serializer/JsonSerializeFormat.h"
#include "../constants/StringConstants.h"
#include "../CSkillHandler.h"
#include "../entities/hero/LeadershipModeContent.h"

void Rewardable::RewardRevealTiles::serializeJson(JsonSerializeFormat & handler)
{
	handler.serializeBool("hide", hide);
	handler.serializeInt("scoreSurface", scoreSurface);
	handler.serializeInt("scoreSubterra", scoreSubterra);
	handler.serializeInt("scoreWater", scoreWater);
	handler.serializeInt("scoreRock", scoreRock);
	handler.serializeInt("radius", radius);
}

Rewardable::Reward::Reward()
	: heroExperience(0)
	, heroExperienceNextLevelPercent(0)
	, heroLevel(0)
	, manaDiff(0)
	, manaBuffer(0)
	, manaPercentage(-1)
	, manaOverflowFactor(0)
	, movePoints(0)
	, movePercentage(-1)
	, moveOverflowFactor(100)
	, primary(4, 0)
	, removeObject(false)
	, spellCast(SpellID::NONE, MasteryLevel::NONE)
{
}

Rewardable::Reward::~Reward() = default;

si32 Rewardable::Reward::calculateManaPoints(const CGHeroInstance * hero) const
{
	const bool spellPointRules = newHorizonsMagic::spellPointRulesActive(hero->getMagicRules());
	int64_t manaScaled = hero->getNormalSpellPoints();
	if (manaPercentage >= 0)
		manaScaled = static_cast<int64_t>(hero->manaLimit()) * manaPercentage / 100;

	if(spellPointRules)
	{
		const int64_t normalCapacity = hero->manaLimit();
		manaScaled = std::clamp<int64_t>(manaScaled, 0, normalCapacity);

		// In the two-pool rules, a negative fixed mana reward is a cost. It drains
		// Buffer first, so only the part of the cost left after Buffer can lower
		// the displayed/returned Normal value.
		if(manaDiff < 0)
		{
			const int64_t cost = -static_cast<int64_t>(manaDiff);
			const int64_t bufferSpent = std::min<int64_t>(cost, hero->getBufferSpellPoints());
			manaScaled = std::max<int64_t>(0, manaScaled - (cost - bufferSpent));
			return static_cast<si32>(manaScaled);
		}
	}

	const int64_t manaMissing = std::max<int64_t>(0, static_cast<int64_t>(hero->manaLimit()) - manaScaled);
	const int64_t manaGranted = std::min<int64_t>(manaMissing, manaDiff);
	const int64_t manaOverflow = static_cast<int64_t>(manaDiff) - manaGranted;
	const int64_t manaOverLimit = manaOverflow * manaOverflowFactor / 100;
	int64_t manaOutput = manaScaled + manaGranted + manaOverLimit;
	if(spellPointRules)
		manaOutput = std::min<int64_t>(manaOutput, hero->manaLimit());

	const int64_t minimum = spellPointRules ? 0 : std::numeric_limits<si32>::min();
	return static_cast<si32>(std::clamp<int64_t>(manaOutput, minimum, std::numeric_limits<si32>::max()));
}

si32 Rewardable::Reward::calculateMovePoints(const CGHeroInstance * hero) const
{
	si32 moveScaled = hero->movementPointsRemaining();
	si32 moveLimit = hero->movementPointsLimit();

	if (movePercentage >= 0)
		moveScaled = moveLimit * movePercentage / 100;

	si32 moveMissing   = std::max(0, moveLimit - moveScaled);
	si32 moveGranted   = std::min(moveMissing, movePoints);
	si32 moveOverflow  = movePoints - moveGranted;
	si32 moveOverLimit = moveOverflow * moveOverflowFactor / 100;
	si32 moveOutput    = moveScaled + moveGranted + moveOverLimit;

	return std::max(0, moveOutput);
}

bool Rewardable::Reward::refillsToDailyLimit() const
{
	return movePercentage > 0 || (movePoints > 0 && moveOverflowFactor < 100);
}

/// What an item adds to the resources of a place that had guards.
static ResourceSet guardedTreasureBonus(const ResourceSet & resources, const CGHeroInstance * hero, Obj place)
{
	static const std::set<Obj> GUARDED = {Obj::CREATURE_BANK, Obj::CRYPT, Obj::DERELICT_SHIP, Obj::DRAGON_UTOPIA, Obj::PYRAMID, Obj::SHIPWRECK};
	ResourceSet result;
	const int64_t percent = hero && GUARDED.contains(place) ? hero->valOfBonuses(BonusType::GUARDED_TREASURE) : 0;
	if(percent > 0)
		for(size_t resource = 0; resource < resources.size(); ++resource)
			if(resources[resource] > 0)
				result[resource] = static_cast<TResource>(resources[resource] * percent / 100);
	return result;
}

ResourceSet Rewardable::Reward::visitResources(const CGHeroInstance * hero, std::optional<Obj> sourceObject) const
{
	return sourceObject ? newHorizonsEstates::visitReward(resources, hero)
		+ newHorizonsHeroes::goldSnifferBonus(resources, hero, sourceObject)
		+ guardedTreasureBonus(resources, hero, *sourceObject) : resources;
}

Component Rewardable::Reward::getDisplayedComponent(const CGHeroInstance * h, std::optional<Obj> sourceObject) const
{
	std::vector<Component> comps;
	loadComponents(comps, h, sourceObject);

	if (!comps.empty())
		return comps.front();

	// Rewardable requested component that represent such rewards, to be used as button in UI selection dialog, e.g. Chest with its experience / money pick
	// However reward is either completely empty OR has no rewards that target hero can receive OR these rewards have no visible component (e.g. movement)
	// Such cases are unreachable in H3, however can be reached by mods
	logMod->warn("Failed to find displayed component for reward!");
	return Component(ComponentType::NONE, 0);
}

void Rewardable::Reward::loadComponents(std::vector<Component> & comps, const CGHeroInstance * h,
	std::optional<Obj> sourceObject) const
{
	for (auto comp : extraComponents)
		comps.push_back(comp);
	
	for (auto & bonus : heroBonuses)
	{
		if (bonus->type == BonusType::MORALE)
			comps.emplace_back(ComponentType::MORALE, bonus->val);
		if (bonus->type == BonusType::LUCK)
			comps.emplace_back(ComponentType::LUCK, bonus->val);
	}
	
	appendExperienceComponents(comps, *this, h, sourceObject);

	if (manaDiff || manaPercentage >= 0 || manaBuffer != 0)
	{
		const int64_t normalChange = h ? static_cast<int64_t>(calculateManaPoints(h)) - h->getNormalSpellPoints() : manaDiff;
		const int64_t bufferSpent = h && newHorizonsMagic::spellPointRulesActive(h->getMagicRules()) && manaDiff < 0
			? std::min<int64_t>(-static_cast<int64_t>(manaDiff), h->getBufferSpellPoints())
			: 0;
		const int64_t baselineNormal = h && manaPercentage >= 0
			? std::clamp<int64_t>(int64_t{h->manaLimit()} * manaPercentage / 100, 0, h->manaLimit())
			: (h ? h->getNormalSpellPoints() : 0);
		const int64_t bufferGain = h && newHorizonsMagic::spellPointRulesActive(h->getMagicRules())
			? newHorizonsHeroes::rewardBufferGain(*h, baselineNormal, std::max(0, manaDiff), manaBuffer, bufferSpent)
			: manaBuffer;
		const int64_t totalChange = normalChange - bufferSpent + bufferGain;
		comps.emplace_back(ComponentType::MANA, static_cast<si32>(std::clamp<int64_t>(totalChange,
			std::numeric_limits<si32>::min(), std::numeric_limits<si32>::max())));
	}

	appendPrimaryStudyComponents(comps, *this, h, sourceObject);

	for(const auto & entry : secondary)
	{
		const auto replaced = h ? leadershipModeContent::grantedSkill(h->cb, newHorizonsMagic::replacementSkill(h->getMagicRules(), entry.first)) : entry.first;
		const auto skillID = h
			? h->compiledDevelopment()->normalizeRewardSkill(replaced)
			: std::optional<SecondarySkill>(replaced);
		if(!skillID)
			continue;
		int levelsGained = entry.second;
		int currentLevel = h ? h->getSecSkillLevel(*skillID) : 0;
		int finalLevel = std::clamp<int>(currentLevel + levelsGained, MasteryLevel::NONE, MasteryLevel::EXPERT);
		if (finalLevel == MasteryLevel::NONE)
			comps.emplace_back(ComponentType::SEC_SKILL, *skillID);
		else
			comps.emplace_back(ComponentType::SEC_SKILL, *skillID, finalLevel);
	}

	for(const auto & entry : grantedArtifacts)
		comps.emplace_back(ComponentType::ARTIFACT, entry);

	for(const auto & entry : takenArtifacts)
		comps.emplace_back(ComponentType::ARTIFACT, entry);

	for(const auto & entry : takenArtifactSlots)
	{
		if (h)
		{
			const auto & slotContent = h->getSlot(entry);
			if (slotContent->artifactID.hasValue())
				comps.emplace_back(ComponentType::ARTIFACT, slotContent->getArt()->getTypeId());
		}
	}

	for(const SpellID & spell : grantedScrolls)
		comps.emplace_back(ComponentType::SPELL, spell);

	for(const SpellID & spell : takenScrolls)
		comps.emplace_back(ComponentType::SPELL, spell);

	for(const auto & entry : spells)
	{
		const auto * spell = entry.toEntity(LIBRARY);
		const auto learningStatus = h
			? h->getSpellLearningStatus(spell, true)
			: CGHeroInstance::SpellLearningStatus::LEARNABLE;
		const bool learnable = learningStatus == CGHeroInstance::SpellLearningStatus::LEARNABLE;
		Component component(ComponentType::SPELL, entry, learnable ? 0 : -1);

		if(h && learningStatus == CGHeroInstance::SpellLearningStatus::INSUFFICIENT_SCHOOL)
		{
			const auto & rules = h->getMagicRules();
			const auto requiredRank = newHorizonsMagic::requiredSchoolRank(rules, entry);
			const auto schoolSkills = newHorizonsMagic::spellSchoolSkills(rules, entry);
			if(requiredRank > 0 && !schoolSkills.empty())
			{
				MetaString reason;
				reason.appendTextID("new-horizons.adventure.spellLearning.requires");
				reason.appendTextID("core.skilllev", requiredRank - 1);
				reason.appendTextID("new-horizons.adventure.spellLearning.proficiencyIn");
				for(size_t index = 0; index < schoolSkills.size(); ++index)
				{
					if(index > 0)
						reason.appendTextID("new-horizons.adventure.spellLearning.or");
					reason.appendTextID(LIBRARY->skillh->getById(schoolSkills[index])->getNameTextID());
				}
				component.helpReason = std::move(reason);
			}
		}

		comps.push_back(std::move(component));
	}

	for(const auto & entry : creatures)
		comps.emplace_back(ComponentType::CREATURE, entry.getId(), entry.getCount());

	loadResourceComponents(comps, h, sourceObject);
}

void Rewardable::Reward::serializeJson(JsonSerializeFormat & handler)
{
	if(!handler.saving)
	{
		const auto & rewardNode = handler.getCurrent();
		if(rewardNode.isStruct() && rewardNode.Struct().contains("primaryExperienceReward")
			&& rewardNode["primaryExperienceReward"].getType() != JsonNode::JsonType::DATA_BOOL)
			throw std::runtime_error("Reward primaryExperienceReward must be a boolean");
	}
	if(handler.saving && manaBuffer < 0)
		throw std::runtime_error("Buffer reward cannot be negative");
	if(handler.saving && (heroExperienceNextLevelPercent < 0
		|| heroExperienceNextLevelPercent > MAX_HERO_EXPERIENCE_NEXT_LEVEL_PERCENT))
		throw std::runtime_error("Reward next-level Experience percentage must be between 0 and 100");
	resources.serializeJson(handler, "resources");
	handler.serializeBool("removeObject", removeObject);
	handler.serializeInt("manaPercentage", manaPercentage);
	handler.serializeInt("movePercentage", movePercentage);
	handler.serializeInt("manaBuffer", manaBuffer, 0);
	if(!handler.saving && manaBuffer < 0)
		throw std::runtime_error("Buffer reward cannot be negative");
	handler.serializeInt("heroExperience", heroExperience);
	handler.serializeBool("primaryExperienceReward", primaryExperienceReward, false);
	handler.serializeInt("heroExperienceNextLevelPercent", heroExperienceNextLevelPercent, 0);
	if(!handler.saving && (heroExperienceNextLevelPercent < 0
		|| heroExperienceNextLevelPercent > MAX_HERO_EXPERIENCE_NEXT_LEVEL_PERCENT))
		throw std::runtime_error("Invalid next-level Experience reward percentage");
	handler.serializeInt("heroLevel", heroLevel);
	handler.serializeInt("manaDiff", manaDiff);
	handler.serializeInt("manaOverflowFactor", manaOverflowFactor);
	handler.serializeInt("movePoints", movePoints);
	handler.serializeInt("moveOverflowFactor", moveOverflowFactor, 100);
	handler.serializeIdArray("artifacts", grantedArtifacts);
	handler.serializeIdArray("takenArtifacts", takenArtifacts);
	handler.serializeIdArray("takenArtifactSlots", takenArtifactSlots);
	handler.serializeIdArray("scrolls", grantedScrolls);
	handler.serializeIdArray("takenScrolls", takenScrolls);
	handler.serializeIdArray("spells", spells);
	handler.enterArray("creatures").serializeStruct(creatures);
	handler.enterArray("primary").serializeArray(primary);
	{
		auto a = handler.enterArray("secondary");
		std::vector<std::pair<SecondarySkill, si32>> fieldValue(secondary.begin(), secondary.end());
		a.serializeStruct<std::pair<SecondarySkill, si32>>(fieldValue, [](JsonSerializeFormat & h, std::pair<SecondarySkill, si32> & e)
		{
			h.serializeId("skill", e.first);
			h.serializeId("level", e.second, 0, [](const std::string & i){return vstd::find_pos(NSecondarySkill::levels, i);}, [](si32 i){return NSecondarySkill::levels.at(i);});
		});
		a.syncSize(fieldValue);
		secondary = std::map<SecondarySkill, si32>(fieldValue.begin(), fieldValue.end());
	}
	
	{
		auto a = handler.enterArray("creaturesChange");
		std::vector<std::pair<CreatureID, CreatureID>> fieldValue(creaturesChange.begin(), creaturesChange.end());
		a.serializeStruct<std::pair<CreatureID, CreatureID>>(fieldValue, [](JsonSerializeFormat & h, std::pair<CreatureID, CreatureID> & e)
		{
			h.serializeId("creature", e.first, CreatureID{});
			h.serializeId("amount", e.second, CreatureID{});
		});
		creaturesChange = std::map<CreatureID, CreatureID>(fieldValue.begin(), fieldValue.end());
	}
	
	{
		auto a = handler.enterStruct("spellCast");
		a->serializeId("spell", spellCast.first, SpellID{});
		a->serializeInt("level", spellCast.second);
	}
}

void Rewardable::Reward::validateBonusSerialization(BonusSerializationContext context) const
{
	if(context.adjacencyFiltersSupported && context.ordinaryRangedSpecialtiesSupported
		&& context.ordinaryMaintenanceSpecialtiesSupported && context.ordinaryCombatSpecialtiesSupported
		&& context.extendedOrdinarySpecialtiesSupported && context.passiveFactionSkillsSupported) return;
	for(const auto * bonuses : {&heroBonuses, &playerBonuses, &commanderBonuses})
		for(const auto & bonus : *bonuses)
			if(bonus) bonus->validateAdjacencyCapabilitySerialization(context);
}
