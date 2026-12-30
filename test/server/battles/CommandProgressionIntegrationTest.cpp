/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTestFixture.h"
#include "../../hero/HistoricalCapabilityRules.h"
#include "../../hero/HistoricalLevelOfferFixture.h"
#include "../../../server/CGameHandler.h"
#include "../../HeroLevelUpTestReplies.h"
#include "../../../server/queries/MapQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../lib/networkPacks/PacksForServer.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/campaign/CampaignState.h"

namespace
{
using namespace newHorizonsHeroes;

template<typename Packet> Packet wire(const Packet & outgoing)
{
	CMemorySerializer memory;
	const CPack * base = &outgoing;
	memory.oser & base;
	std::unique_ptr<CPack> incoming;
	memory.iser & incoming;
	const auto * typed = dynamic_cast<const Packet *>(incoming.get());
	if(!typed)
		throw std::runtime_error("Command packet registration mismatch");
	return *typed;
}

class CommandProgressionIntegrationTest : public BattleTestFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		BattleTestFixture::mapLoaded(map);
		// V5 awards use the original flat hero level choice alongside Command.
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, historicalCapabilityRulesV5());
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, historicalLevelOffer::heroes());
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, historicalLevelOffer::beforeRerolls());
	}
	SecondarySkill authority() const { return SecondarySkill(SecondarySkill::decode("new-horizons:authority")); }
	SecondarySkill learning() const { return SecondarySkill(SecondarySkill::decode("new-horizons:learning")); }
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0))
			.heroGarrison({{CreatureID(0), 1}})
			.hero({8, 5, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PlayerColor(1))
			.heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(builder));
		server.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(server, gameState());
		gameHandler->randomizer->setSeed(seed);
		attackerSideHero = findHeroByOwner(PlayerColor(0));
		ASSERT_NE(attackerSideHero, nullptr);
		ASSERT_TRUE(attackerSideHero->getArmyCommandRules());
		ASSERT_EQ(attackerSideHero->getSecSkillLevel(authority()), 0);
		gameHandler->onAdvInterfaceReady(PlayerColor(0));
	}
	void answerOrdinary()
	{
		const auto query = openLevelUp(*gameHandler, PlayerColor(0));
		ASSERT_TRUE(query);
		const size_t count = query->hlu.skills.size() + query->hlu.perks.size();
		for(const bool avoidLearning : {true, false})
			for(size_t offset = 0; offset < std::max<size_t>(1, count); ++offset)
			{
				const size_t index = count ? (query->hlu.skills.size() + offset) % count : 0;
				if(index < query->hlu.skills.size() && (query->hlu.skills[index] == authority()
					|| (avoidLearning && query->hlu.skills[index] == learning())))
					continue;
				if(index >= query->hlu.skills.size() && index < count
					&& query->hlu.perks[index - query->hlu.skills.size()].selection.perkId == "new-horizons:learning.prodigy")
					continue;
				if(isValidReply(*gameHandler, *query, static_cast<int32_t>(index)))
				{
					ASSERT_TRUE(answerChoice(*gameHandler, query, static_cast<int32_t>(index)));
					return;
				}
			}
		FAIL() << "No non-Authority ordinary choice in the deterministic fixture";
	}
	/// Answers the level's choice and then the perks that an outside Skill grant still owes.
	void answerLevelAndOwedPerks()
	{
		ASSERT_NO_FATAL_FAILURE(answerOrdinary());
		for(size_t budget = 0; budget < 10 && openLevelUp(*gameHandler, PlayerColor(0)); ++budget)
			ASSERT_NO_FATAL_FAILURE(answerOrdinary());
	}
	void advanceTo(uint32_t level)
	{
		gameHandler->giveExperience(attackerSideHero,
			static_cast<TExpType>(LIBRARY->heroh->reqExp(level)) - attackerSideHero->exp);
		for(size_t budget = 0; budget < 100; ++budget)
		{
			answerChampionClass(*gameHandler, attackerSideHero);
			const auto query = openChoice(*gameHandler, PlayerColor(0));
			if(!query)
				break;
			if(query->kind == HeroChoiceKind::COMMAND_ENHANCEMENT)
				ASSERT_TRUE(answerChoice(*gameHandler, query, static_cast<int>(CommandEnhancement::FORTUNE)));
			else
				ASSERT_NO_FATAL_FAILURE(answerOrdinary());
		}
		ASSERT_EQ(attackerSideHero->level, level);
		ASSERT_FALSE(hasOpenQuestion(*gameHandler, PlayerColor(0)));
	}
	/// The offer that the hero's open Command choice shows.
	std::optional<CommandEnhancementOffer> openEnhancement() const
	{
		const auto & current = attackerSideHero->getChoices().current;
		if(!current || current->kind != HeroChoiceKind::COMMAND_ENHANCEMENT)
			return std::nullopt;
		return prepareCommandEnhancementOffer(attackerSideHero->id, attackerSideHero->getOwner(),
			attackerSideHero->getCommandState(), attackerSideHero->getArmyCommandRules());
	}

	void preparePendingAward()
	{
		// Match AuthorityDuringOrdinaryChoice.
		ASSERT_NO_FATAL_FAILURE(advanceTo(6));
		gameHandler->giveExperience(attackerSideHero,
			static_cast<TExpType>(LIBRARY->heroh->reqExp(7)) - attackerSideHero->exp);
		ASSERT_EQ(attackerSideHero->level, 7u);
		ASSERT_TRUE(attackerSideHero->hasPendingCommandLevelEvent());
		gameHandler->changeSecSkill(attackerSideHero, authority(), 3, ChangeValueMode::ABSOLUTE);
		ASSERT_EQ(attackerSideHero->getSecSkillLevel(authority()), 3);
		ASSERT_FALSE(attackerSideHero->getCommandState().nextPending());
		ASSERT_NO_FATAL_FAILURE(answerLevelAndOwedPerks());
		ASSERT_FALSE(attackerSideHero->hasPendingCommandLevelEvent());
		ASSERT_TRUE(attackerSideHero->getCommandState().nextPending());
	}
};
}

TEST_F(CommandProgressionIntegrationTest, OneExperienceGrantRetainsEachIntermediateAcquisitionLevel)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(advanceTo(23));
	const auto & awards = attackerSideHero->getCommandState().getAwards();
	ASSERT_EQ(awards.size(), 3u);
	for(size_t i = 0; i < awards.size(); ++i)
	{
		EXPECT_EQ(awards[i].milestone, 6 + i);
		EXPECT_EQ(awards[i].acquisitionLevel, 16 + 3 * i);
		EXPECT_EQ(awards[i].enhancement, CommandEnhancement::FORTUNE);
		EXPECT_EQ(awards[i].contribution, i == 2 ? 3 : 2);
	}
	EXPECT_FALSE(attackerSideHero->hasPendingCommandLevelEvent());
}

TEST_F(CommandProgressionIntegrationTest, AuthorityDuringOrdinaryChoiceIsCapturedCoherentlyAndReplyRejectionIsAtomic)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(advanceTo(6));
	gameHandler->giveExperience(attackerSideHero,
		static_cast<TExpType>(LIBRARY->heroh->reqExp(7)) - attackerSideHero->exp);
	ASSERT_EQ(attackerSideHero->level, 7u);
	ASSERT_TRUE(attackerSideHero->hasPendingCommandLevelEvent());
	gameHandler->changeSecSkill(attackerSideHero, authority(), 3, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(attackerSideHero->getCommandState().nextPending());
	{
		CampaignState campaign; // The open choice and the progress it holds back travel together.
		const auto restored = campaign.crossoverDeserialize(campaign.crossoverSerialize(attackerSideHero), &gameState()->getMap());
		EXPECT_TRUE(restored->hasPendingCommandLevelEvent());
		EXPECT_TRUE(restored->getChoices().current);
		EXPECT_EQ(restored->getCommandState(), attackerSideHero->getCommandState());
	}
	HeroLevelUp duplicate;
	duplicate.heroId = attackerSideHero->id;
	EXPECT_THROW(gameState()->apply(duplicate), std::runtime_error);
	EXPECT_EQ(attackerSideHero->level, 7u);
	ASSERT_NO_FATAL_FAILURE(answerLevelAndOwedPerks());
	const auto query = openChoice(attackerSideHero);
	const auto offer = openEnhancement();
	ASSERT_TRUE(query && offer);
	EXPECT_EQ(offer->milestone, 6);
	EXPECT_EQ(offer->acquisitionLevel, 7u);
	EXPECT_EQ(offer->options[5].contribution, 1);
	const auto before = attackerSideHero->getCommandState();
	auto stale = choiceReply(*query, 0);
	stale.id = QueryID(query->queryID.getNum() + 1);
	EXPECT_FALSE(gameHandler->heroChoiceReply(stale));
	EXPECT_FALSE(answerChoice(*gameHandler, query, 9));
	EXPECT_FALSE(answerChoice(*gameHandler, query, -1));
	auto foreign = choiceReply(*query, 0);
	foreign.player = PlayerColor(1);
	EXPECT_FALSE(gameHandler->heroChoiceReply(foreign));
	EXPECT_EQ(attackerSideHero->getCommandState(), before);
	EXPECT_TRUE(attackerSideHero->getChoices().isCurrent(query->queryID));
	HeroCommandEnhancementChosen forged;
	forged.offer = *offer;
	forged.offer.options[5].contribution = 99;
	forged.choice = 5;
	EXPECT_THROW(gameState()->apply(forged), std::runtime_error);
	EXPECT_EQ(attackerSideHero->getCommandState(), before);
	const auto decoded = wire(choiceReply(*query, 5));
	ASSERT_TRUE(gameHandler->heroChoiceReply(decoded));
	EXPECT_FALSE(gameHandler->heroChoiceReply(decoded));
	EXPECT_EQ(attackerSideHero->getCommandState().getAwards().front().contribution, 1);
}

TEST_F(CommandProgressionIntegrationTest, PendingAwardSurvivesHeroAndCampaignRoundtripsAndResumesFromSavedValues)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(preparePendingAward());
	const auto original = openEnhancement();
	ASSERT_TRUE(original);
	ASSERT_EQ(original->milestone, 6);
	ASSERT_EQ(original->acquisitionLevel, 7u);
	const auto copiedHero = CMemorySerializer::deepCopy(*attackerSideHero, gameState().get());
	ASSERT_TRUE(copiedHero);
	EXPECT_EQ(copiedHero->getCommandState(), attackerSideHero->getCommandState());
	EXPECT_EQ(copiedHero->getChoices(), attackerSideHero->getChoices());
	const auto saved = attackerSideHero->commandProgressionToJson();
	copiedHero->restoreCommandProgression(saved);
	EXPECT_EQ(copiedHero->commandProgressionToJson(), saved);
	CampaignState campaign;
	const auto crossover = campaign.crossoverSerialize(attackerSideHero);
	const auto restored = campaign.crossoverDeserialize(crossover, &gameState()->getMap());
	EXPECT_EQ(restored->getCommandState(), attackerSideHero->getCommandState());
	// Recreate only the simulation handler, just as after loading a save.
	auto resumed = std::make_shared<CGameHandler>(server, gameState());
	resumed->onAdvInterfaceReady(PlayerColor(0));
	const auto query = openEnhancement();
	ASSERT_TRUE(query);
	EXPECT_EQ(*query, *original);
	HeroCommandEnhancementDialog dialog;
	dialog.queryID = attackerSideHero->getChoices().current->id;
	dialog.offer = *query;
	EXPECT_EQ(wire(dialog).offer, *query);
	HeroCommandEnhancementChosen chosen;
	chosen.offer = wire(dialog).offer;
	chosen.choice = 8;
	auto accepted = wire(chosen);
	gameState()->apply(accepted);
	EXPECT_THROW(gameState()->apply(accepted), std::runtime_error);
	EXPECT_EQ(attackerSideHero->getCommandState().getAwards().front().contribution, 5);
}

TEST_F(CommandProgressionIntegrationTest, CoherentEventWireRejectsWrongLevelAndDuplicateWithoutMutation)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	HeroLevelUp level;
	level.heroId = attackerSideHero->id;
	level.player = PlayerColor(0);
	level.reachedLevel = static_cast<int>(attackerSideHero->level) + 1;
	gameState()->apply(level);
	HeroCommandProgression event;
	event.hero = attackerSideHero->id;
	event.level = attackerSideHero->level;
	event.authorityRank = attackerSideHero->getPerkSkillRank("new-horizons:authority");
	const auto before = attackerSideHero->getCommandState();
	auto decoded = wire(event);
	++decoded.level;
	EXPECT_THROW(gameState()->apply(decoded), std::runtime_error);
	EXPECT_EQ(attackerSideHero->getCommandState(), before);
	EXPECT_TRUE(attackerSideHero->hasPendingCommandLevelEvent());
	decoded = wire(event);
	gameState()->apply(decoded);
	const auto after = attackerSideHero->getCommandState();
	EXPECT_THROW(gameState()->apply(decoded), std::runtime_error);
	EXPECT_EQ(attackerSideHero->getCommandState(), after);
}

TEST_F(CommandProgressionIntegrationTest, OfferIsAnsweredWhateverQueryTheServerHasOpen)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(preparePendingAward());
	const auto query = openChoice(attackerSideHero);
	ASSERT_TRUE(query);
	ASSERT_EQ(query->kind, HeroChoiceKind::COMMAND_ENHANCEMENT);
	EXPECT_FALSE(gameHandler->queries->topQuery(PlayerColor(0)));
	auto covering = std::make_shared<TimerPauseQuery>(gameHandler.get(), PlayerColor(0));
	gameHandler->queries->addQuery(covering);
	const auto before = attackerSideHero->getCommandState();
	ASSERT_TRUE(answerChoice(*gameHandler, query, 0)) << "the open query has nothing to do with the choice";
	EXPECT_NE(attackerSideHero->getCommandState(), before);
	EXPECT_EQ(gameHandler->queries->topQuery(PlayerColor(0)), covering);
	gameHandler->queries->popQuery(covering);
}
