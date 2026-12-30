/*
 * CSpell.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include <vcmi/spells/Spell.h>
#include <vcmi/spells/Magic.h>
#include "SpellAnimationItem.h"

#include "../bonuses/Bonus.h"
#include "../json/JsonNode.h"
#include "../Color.h"

class CSpell;
class IAdventureSpellMechanics;
class CBattleInfoCallback;
class AdventureSpellCastParameters;
class SpellCastEnvironment;
class JsonSerializeFormat;
namespace resistance { struct MagicHitRecord; }
namespace newHorizonsSpellDamage { struct HitBonuses; }

namespace test
{
	class CSpellTest;
}

namespace spells
{
	class ISpellMechanicsFactory;
	class IBattleCast;
	struct RecipientConditionContext;
	enum class RecipientConditionResult;
}

class DLL_LINKAGE CSpell : public spells::Spell
{
public:
	struct ProjectileInfo
	{
		///in radians. Only positive value. Negative angle is handled by vertical flip
		double minimumAngle;

		///resource name
		AnimationPath resourceName;
	};

	struct DLL_LINKAGE AnimationInfo
	{
		///displayed on all affected targets.
		SpellAnimationQueue affect;

		///displayed on secondary affected targets instead of "affect" (e.g. the sacrificed unit for Sacrifice). Empty = use "affect".
		SpellAnimationQueue affectSecondary;

		///displayed on caster.
		SpellAnimationQueue cast;

		///displayed on target hex. If spell was cast with no target selection displayed on entire battlefield (f.e. ARMAGEDDON)
		SpellAnimationQueue hit;

		///displayed "between" caster and (first) target. Ignored if spell was cast with no target selection.
		///use selectProjectile to access
		std::vector<ProjectileInfo> projectile;

		///jagged ray drawn between consecutive affected targets (e.g. chain lightning). Empty = no ray.
		std::vector<RayColor> ray;

		///midpoint-displacement amplitude of the ray, as a fraction of each segment's length
		float rayJaggedness = 0.f;

		///delay in seconds before the ray jumps to each next target
		float rayHopDelay = 0.1f;

		///thickness in pixels of each of the ray's color sub-lines
		int rayWidth = 1;

		AnimationPath selectProjectile(const double angle) const;
	} animationInfo;

public:
	struct LevelInfo
	{
		si32 cost = 0;
		si32 power = 0;

		bool smartTarget = true;
		bool clearTarget = false;
		bool clearAffected = false;
		std::vector<int> range = { 0 };

		//TODO: remove these two when AI will understand special effects
		JsonNode effects; //deprecated
		JsonNode cumulativeEffects; //deprecated

		JsonNode battleEffects;
		JsonNode adventureEffect;
	};

	/** \brief Low level accessor. Don`t use it if absolutely necessary
	 *
	 * \param level. spell school level
	 * \return Spell level info structure
	 *
	 */
	const CSpell::LevelInfo & getLevelInfo(const int32_t level) const;

	SpellID id;
	std::string identifier;
	std::string modScope;
public:
	struct DLL_LINKAGE TargetInfo
	{
		spells::AimType type;
		bool smart;
		bool massive;
		bool clearAffected;

		TargetInfo(const CSpell * spell, const int32_t level, spells::Mode mode);
	};

	using BTVector = std::vector<BonusType>;


	std::set<SpellSchool> schools;
	std::map<FactionID, si32> probabilities; //% chance to gain for castles

	bool onlyOnWaterMap; //Spell will be banned on maps without water
	std::vector<SpellID> counteredSpells; //spells that are removed when effect of this spell is placed on creature (for bless-curse, haste-slow, and similar pairs)

	JsonNode targetCondition; //custom condition on what spell can affect

	/// Actual damage theme used by elemental bonuses; independent of Magic Schools.
	SpellDamageElement getDamageElement() const { return damageElement; }
	/// Magic Penetration the spell itself carries, in percent: not limited by
	/// the cap on what a hero adds. A target that refuses penetration keeps
	/// its Magic Resistance.
	int32_t getMagicPenetration() const { return magicPenetration; }
	/// The spell reaches stacks that are immune to it (spell-level and spell
	/// immunities, Spell Grounding, element immunity) and damages them fully.
	bool piercesImmunities() const { return immunityPiercing; }
	/// The Magic Resistance of the target does not count against the hits of the spell. Immunities, Spell
	/// Grounding and protections against an element do.
	bool ignoresMagicResistance() const { return resistanceIgnoring; }

	CSpell();
	~CSpell();

	int64_t calculateDamage(const spells::Caster * caster) const override;

	bool hasSchool(SpellSchool school) const override;
	bool canCastOnSelf() const override;
	bool canCastOnlyOnSelf() const override;
	bool canCastWithoutSkip() const override;

	/**
	 * Calls cb for each school this spell belongs to
	 *
	 * Set stop to true to abort looping
	 */
	void forEachSchool(const std::function<void(const SpellSchool &, bool &)> & cb) const override;

	spells::AimType getTargetType() const;

	bool hasEffects() const;
	void getEffects(std::vector<Bonus> & lst, const int level, const bool cumulative, const si32 duration, std::optional<si32 *> maxDuration = std::nullopt) const;

	bool hasBattleEffects() const;

	int32_t getCost(const int32_t skillLevel) const override;

	si32 getProbability(const FactionID & factionId) const;

	int32_t getBasePower() const override;
	int32_t getLevelPower(const int32_t skillLevel) const override;

	int32_t getIndex() const override;
	int32_t getIconIndex() const override;
	std::string getJsonKey() const override;
	std::string getModScope() const override;
	SpellID getId() const override;

	std::string getNameTextID() const override;
	std::string getNameTranslated() const override;

	std::string getDescriptionTextID(int32_t level) const override;
	std::string getDescriptionTranslated(int32_t level) const override;
	std::string getAdventureEffectTextID(const std::string & effectType, const std::string & field) const;

	int32_t getLevel() const override;

	bool isPositive() const override;
	bool isNegative() const override;
	bool isNeutral() const override;
	bool isMagical() const override;
	bool isPersistent() const override;

	bool isDamage() const override;
	bool isOffensive() const override;

	bool isSpecial() const override;
	/// The cast adds no stock "X casts Y" log line: the spell's effect writes its own.
	bool isSilentCast() const { return silentCast; }
	bool isCommonHeroSpell() const override;

	bool isAdventure() const override;
	bool isCombat() const override;
	bool isCreatureAbility() const override;

	void registerIcons(const IconRegistar & cb) const override;

	const ImagePath & getIconImmune() const; ///< Returns resource name of icon for SPELL_IMMUNITY bonus
	const std::string & getIconBook() const;
	const std::string & getIconEffect() const;
	const std::string & getIconScenarioBonus() const;
	const std::string & getIconScroll() const;

	const AudioPath & getCastSound() const;

	friend class CSpellHandler;
	friend class Graphics;
	friend class test::CSpellTest;
	friend class NewHorizonsBattleFormAITest;
public:
	///internal interface (for callbacks)

	///Checks general but spell-specific problems. Use only during battle.
	bool canBeCast(const CBattleInfoCallback * cb, spells::Mode mode, const spells::Caster * caster) const;
	bool canBeCast(spells::Problem & problem, const CBattleInfoCallback * cb, spells::Mode mode,
		const spells::Caster * caster) const;

public:
	///Server logic. Has write access to GameState via packets.
	///May be executed on client side by (future) non-cheat-proof scripts.

	bool adventureCast(SpellCastEnvironment * env, const AdventureSpellCastParameters & parameters) const;

public://internal, for use only by Mechanics classes
	///applies caster`s secondary skills and affectedCreature`s to raw damage
	///perkMagicalDamageReductionBasisPoints is an additional independent target-side source.
	///With addedBonuses all caster bonuses count once as one sum; without, they multiply each other.
	int64_t adjustRawDamage(const spells::Caster * caster, const battle::Unit * affectedCreature, int64_t rawDamage,
		int ignoreSpellDamageReductionPercent = 0, int magicalDamageReductionBasisPoints = 0,
		int finalDamageMultiplierPercent = 100, bool useIndependentMagicalDamageReduction = false,
		bool useFractionalMagicalDamageReduction = false, bool applyCasterBonuses = true,
		int perkMagicalDamageReductionBasisPoints = 0,
		const std::vector<int> & independentPenetrationsPercent = {}, resistance::MagicHitRecord * hit = nullptr,
		const newHorizonsSpellDamage::HitBonuses * addedBonuses = nullptr) const;
	/// Exact current source presence, independent of integer damage rounding.
	/// Uses the same matching-school/ANY, Hold the Line and perk sources as damage.
	bool hasApplicableMagicalDamageReduction(const battle::Unit * affectedCreature,
		int magicalDamageReductionBasisPoints = 0, int perkMagicalDamageReductionBasisPoints = 0,
		bool useFractionalMagicalDamageReduction = true) const;

	///returns raw damage or healed HP
	int64_t calculateRawEffectValue(int32_t effectLevel, int32_t basePowerMultiplier, int32_t levelPowerMultiplier, int32_t powerDivisor = 1) const;

	const IAdventureSpellMechanics & getAdventureMechanics() const;
	std::unique_ptr<spells::Mechanics> battleMechanics(const spells::IBattleCast * event) const;
	spells::RecipientConditionResult checkRecipient(const spells::RecipientConditionContext & context, const battle::Unit * target) const;
private:
	std::vector<int> magicalDamageReductionSourcesBasisPoints(const battle::Unit * affectedCreature,
		int magicalDamageReductionBasisPoints, int perkMagicalDamageReductionBasisPoints,
		bool useFractionalMagicalDamageReduction) const;
	int64_t applyElementalDamageBonus(const spells::Caster * caster, int64_t damage) const;
	int64_t applyIncomingElementalDamageBonus(const battle::Unit * affectedCreature, int64_t damage,
		bool protectionInResistance = false) const;
	int64_t applyIncomingMagicalDamageBonus(const battle::Unit * affectedCreature, int64_t damage) const;
	void setIsOffensive(const bool val);
	void setIsRising(const bool val);

	JsonNode convertTargetCondition(const BTVector & immunity, const BTVector & absImmunity, const BTVector & limit, const BTVector & absLimit) const;

	//call this after load or deserialization. cant be done in constructor.
	void setupMechanics();

private:
	si32 defaultProbability;

	bool rising;
	bool damage;
	bool offensive;
	bool special;
	bool nonMagical; //For creature abilities like bind
	bool silentCast = false;
	bool persistent;
	SpellDamageElement damageElement = SpellDamageElement::NONE;
	int32_t magicPenetration = 0;
	bool immunityPiercing = false;
	bool resistanceIgnoring = false;

	std::string attributes; //reference only attributes //todo: remove or include in configuration format, currently unused

	spells::AimType targetType;

	///graphics related stuff
	ImagePath iconImmune;
	std::string iconBook;
	std::string iconEffect;
	std::string iconScenarioBonus;
	std::string iconScroll;

	///sound related stuff
	AudioPath castSound;

	std::vector<LevelInfo> levels;

	si32 level;
	si32 power; //spell's power
	bool combat; //is this spell combat (true) or adventure (false)
	bool creatureAbility; //if true, only creatures can use this spell
	bool castOnSelf; // if set, creature caster can cast this spell on itself
	bool castOnlyOnSelf; // if set, creature caster can cast this spell on itself
	bool castWithoutSkip; // if set the creature will not skip the turn after casting a spell
	bool positive = false; // spell is beneficial for influenced stacks
	bool negative = false; // spell is harmful for influenced stacks; neither set means indifferent

	std::unique_ptr<spells::ISpellMechanicsFactory> mechanics;//(!) do not serialize
	std::unique_ptr<IAdventureSpellMechanics> adventureMechanics;//(!) do not serialize
};
