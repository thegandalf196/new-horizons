/*
 * CGameStateMemory.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "../network/InitializationProfile.h"
#include "CGameState.h"
#include "CGameStateCampaign.h"
#include "TavernHeroesPool.h"
#include "QuestInfo.h"
#include "../StartInfo.h"
#include "../ScopeGuard.h"
#include "../CPlayerState.h"
#include "../GameSettings.h"
#include "../battle/BattleInfo.h"
#include "../bonuses/NativeBonusGraphAccess.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/Limiters.h"
#include "../bonuses/Propagators.h"
#include "../bonuses/Updaters.h"
#include "../campaign/CampaignState.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapObjects/NewHorizonsRecruitmentGrowth.h"
#include "../mapping/CMap.h"
#include "../rmg/CMapGenOptions.h"
#include "../serializer/CMemorySerializer.h"
#include <algorithm>

std::vector<std::byte> CGameState::saveToMemory()
{
	return saveReplaySnapshot().bytes;
}

ReplayPayload CGameState::saveReplaySnapshot()
{
	nhLoadProfile::Phase phase("unclassified-snapshot-write");
	nhLoadProfile::Scope measured(nhLoadProfile::Metric::SnapshotWrite);
	NativeBonusGraphAccess graphAccess;
	// a snapshot is stored inside the replay log itself, so the log must not be part of it.
	// Swapping keeps the serialized layout identical - an empty log is written instead.
	ReplayLog logBackup = replayLog.snapshotPlaceholder();
	std::swap(logBackup, replayLog);
	const auto restoreLog = vstd::makeScopeGuard([this, &logBackup]() { std::swap(logBackup, replayLog); });

	CMemorySerializer serializer;
	serializer.oser & *this;

	auto buffer = serializer.extractBuffer();
	if(nhLoadProfile::active())
		nhLoadProfile::count(nhLoadProfile::Metric::SnapshotBytes, buffer.size());
	return {std::move(buffer), serializer.oser.version};
}

void CGameState::loadFromMemory(std::vector<std::byte> data)
{
	loadReplaySnapshot(ReplayPayload{std::move(data), ESerializationVersion::CURRENT});
}

void CGameState::loadReplaySnapshot(ReplayPayload payload)
{
	nhLoadProfile::Phase phase("unclassified-snapshot-read");
	nhLoadProfile::Scope measured(nhLoadProfile::Metric::SnapshotRead);
	if(nhLoadProfile::active())
		nhLoadProfile::count(nhLoadProfile::Metric::SnapshotBytes, payload.bytes.size());
	replayPayload::requireKnownVersion(payload.version);
	CGameState::noteStateReplaced();
	auto rootMutation = battleRootLifetime.mutate();
	// battles are not part of serialize(), so leftovers of the discarded state have to go explicitly
	currentBattles.clear();

	CMemorySerializer serializer(std::move(payload.bytes));
	serializer.iser.version = payload.version;
	serializer.iser.loadingGamestate = true;
	serializer.iser.cb = this;
	serializer.iser & *this;
	noteStateReplaced();
}

void CGameState::updateOnLoad(const StartInfo & si)
{
	assert(services);
	scenarioOps->playerInfos = si.playerInfos;
	for(auto & i : si.playerInfos)
	{
		// a random-map save stores the original (unpruned) StartInfo, which may list players absent from the actual game state
		if(!players.count(i.first))
			continue;
		players.at(i.first).human = i.second.isControlledByHuman();
		logGlobal->debug("Player %d is controlled by %s, team %d", i.first.getNum(), i.second.isControlledByHuman() ? "human" : "AI", players.at(i.first).team.getNum());
	}
	// pre-TOWN_NAME_TEXT_ID saves carry renames as free-form text; move them into the map container
	for(auto * town : getMap().getObjects<CGTownInstance>())
		if(!town->legacyCustomName.empty())
		{
			town->setCustomName(getMap(), town->legacyCustomName);
			town->legacyCustomName.clear();
		}

	const auto capturedNeutralRequest = scenarioOps->extraOptionsInfo.neutralArmySizePercent;
	const auto capturedLeadershipRequest = scenarioOps->extraOptionsInfo.leadershipMode;
	const auto capturedGovernorsRequest = scenarioOps->extraOptionsInfo.governors;
	const auto capturedDaysMarchRequest = scenarioOps->extraOptionsInfo.daysMarch;
	const auto capturedCaravansRequest = scenarioOps->extraOptionsInfo.caravans;
	const auto capturedFogOfWarRequest = scenarioOps->extraOptionsInfo.fogOfWar;
	const auto capturedTournamentRequest = scenarioOps->extraOptionsInfo.tournament;
	scenarioOps->extraOptionsInfo = si.extraOptionsInfo;
	scenarioOps->extraOptionsInfo.neutralArmySizePercent = capturedNeutralRequest;
	// A load never applies lobby growth. Restart uses the original start
	// options, so recover an admitted choice from the saved map only.
	scenarioOps->extraOptionsInfo.recruitmentGrowthPercent.reset();
	if(initialOpts && initialOpts->mode == EStartMode::NEW_GAME && !map->battleOnly)
	{
		const auto percent = newHorizonsRecruitmentGrowth::percentage(getSettings());
		const auto & choices = ExtraOptionsInfo::RECRUITMENT_GROWTH_CHOICES;
		if(std::ranges::find(choices, percent) != choices.end())
			initialOpts->extraOptionsInfo.recruitmentGrowthPercent = percent;
	}
	scenarioOps->extraOptionsInfo.leadershipMode = capturedLeadershipRequest;
	scenarioOps->extraOptionsInfo.governors = capturedGovernorsRequest;
	scenarioOps->extraOptionsInfo.daysMarch = capturedDaysMarchRequest;
	scenarioOps->extraOptionsInfo.caravans = capturedCaravansRequest;
	scenarioOps->extraOptionsInfo.fogOfWar = capturedFogOfWarRequest;
	scenarioOps->extraOptionsInfo.tournament = capturedTournamentRequest;
	logGlobal->info("Loaded Leadership mode: %s%s", leadershipModes::key(leadershipMode),
		leadershipBypass ? " with the nhnoleadership bypass on" : "");
	logGlobal->info("Loaded Governors: %s", areGovernorsEnabled() ? "on" : "off");
	logGlobal->info("Loaded Day's March: %s", daysMarchEnabled ? "on" : "off");
	logGlobal->info("Loaded Caravans: %s", caravanSettings.enabled ? "on" : "off");
	logGlobal->info("Loaded Fog of War: %s", fogOfWarEnabled ? "on" : "off");
	logGlobal->info("Loaded Tournament: %s", tournamentMatch ? "on" : "off");
	scenarioOps->turnTimerInfo = si.turnTimerInfo;
	scenarioOps->simturnsInfo = si.simturnsInfo;
}
