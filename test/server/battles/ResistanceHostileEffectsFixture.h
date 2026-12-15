/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "HeroCommandFixture.h"
#include "../../battle/ResistanceTestRules.h"

#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/ArcaneInspiration.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsDebuffStatuses.h"
#include "../../../lib/battle/NewHorizonsFactionSpellDamage.h"
#include "../../../lib/battle/NewHorizonsWarcast.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"
#include "../../../lib/battle/resistance/ResistanceRulesBlock.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/AbilityCaster.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../lib/spells/Problem.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/RecipientTimedSpellEffectPreview.h"
#include "../../../lib/spells/SpellBonusProvenance.h"
#include "../../../lib/spells/effects/native/Timed.h"
#include "../../../server/CGameHandler.h"

#include <vcmi/Environment.h>


/// A hero of the attacker's side casting at two pikemen of the defender's,
/// one plain and one with Magic Resistance, under the Resistance rules or not.
class ResistanceHostileEffectsTest : public HeroCommandFixture
{
protected:
	class HostileEffectsEnvironment final : public Environment
	{
		std::shared_ptr<CGameState> state;

	public:
		explicit HostileEffectsEnvironment(std::shared_ptr<CGameState> state)
			: state(std::move(state))
		{}

		const Services * services() const override { return LIBRARY; }
		const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
		const GameCb * game() const override { return state.get(); }
	};

	static std::shared_ptr<const Bonus> spellEffectOf(const CStack & stack, SpellID spell)
	{
		return stack.getBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell)));
	}

	static std::shared_ptr<const Bonus> hostileEffectOf(const CStack & stack, SpellID spell, BonusType type)
	{
		return stack.getBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell)).And(Selector::type()(type)));
	}

	/// Slow's penalty: Initiative under the native rules, Speed in the older data.
	static bool isSlowPenalty(BonusType type)
	{
		return type == BonusType::STACKS_INITIATIVE || type == BonusType::STACKS_SPEED;
	}

	static std::shared_ptr<const Bonus> slowPenaltyOf(const CStack & stack)
	{
		if(auto initiative = hostileEffectOf(stack, SpellID::SLOW, BonusType::STACKS_INITIATIVE))
			return initiative;
		return hostileEffectOf(stack, SpellID::SLOW, BonusType::STACKS_SPEED);
	}

	bool resistanceRules = true;
	/// Runs on the attacker's hero after the game starts, before the battle.
	std::function<void(CGHeroInstance &)> equipCaster;
	CStack * plain = nullptr;
	CStack * resistant = nullptr;
	CStack * abilityStack = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		if(resistanceRules)
			resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	void prepare(SpellID spell, int32_t resistantPercent, std::string_view school = {})
	{
		startGame();
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		attackerSideHero->addSpellToSpellbook(spell);
		if(!school.empty())
			attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(std::string(school))),
				MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		if(equipCaster)
			equipCaster(*attackerSideHero);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 10, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 1000);
		startBattle();
		plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 3), 100);
		resistant = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 7), 100);
		ASSERT_NE(plain, nullptr);
		ASSERT_NE(resistant, nullptr);
		resistant->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_RESISTANCE,
			BonusSource::OTHER, resistantPercent, BonusSourceID()));
		beginCombat();
	}

	/// One hero cast; the side's per-round spell record is put back after it,
	/// so one round can compare the same spell on two stacks.
	bool castAgain(SpellID spell, const CStack * target, std::optional<int32_t> rounds = std::nullopt)
	{
		return castAgainAt(spell, spells::Target{spells::Destination(target)}, rounds);
	}

	bool castAgainAt(SpellID spell, const spells::Target & destination, std::optional<int32_t> rounds = std::nullopt)
	{
		const auto before = battle()->getSide(BattleSide::ATTACKER);
		const auto * entity = spell.toSpell();
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, entity);
		if(rounds)
			cast.setEffectDuration(*rounds);
		spells::detail::ProblemImpl problem;
		const auto mechanics = entity->battleMechanics(&cast);
		if(!mechanics->canBeCast(problem) || !mechanics->canBeCastAt(destination, problem))
		{
			std::vector<std::string> reasons;
			problem.getAll(reasons);
			for(const auto & reason : reasons)
				logGlobal->error("Cast refused: %s", reason);
			return false;
		}
		cast.cast(gameHandler->spellEnv.get(), destination);
		battle()->getSide(BattleSide::ATTACKER) = before;
		return true;
	}

	/// A creature's spell-like ability: a pikeman of the attacker's side casts
	/// it at the target for the given rounds, as an affliction is cast.
	void creatureCast(SpellID spell, const CStack * target, int32_t rounds)
	{
		if(!abilityStack)
			abilityStack = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(2, 5), 10);
		ASSERT_NE(abilityStack, nullptr);
		spells::AbilityCaster ability(abilityStack, 0);
		spells::BattleCast cast(battle(), &ability, spells::Mode::PASSIVE, spell.toSpell());
		cast.setSpellLevel(0);
		cast.setEffectDuration(rounds);
		cast.cast(gameHandler->spellEnv.get(), spells::Target{spells::Destination(target)});
	}

	void castAtBoth(SpellID spell, std::optional<int32_t> rounds = std::nullopt)
	{
		ASSERT_TRUE(castAgain(spell, plain, rounds));
		ASSERT_TRUE(castAgain(spell, resistant, rounds));
	}

	std::vector<std::byte> savedRandomizer() const
	{
		CMemorySerializer wire;
		wire.oser & *gameHandler->randomizer;
		return wire.extractBuffer();
	}
};

class ResistanceHostileEffectsWithoutTheRulesTest : public ResistanceHostileEffectsTest
{
protected:
	ResistanceHostileEffectsWithoutTheRulesTest() { resistanceRules = false; }
};
