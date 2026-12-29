/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "PlayLevels.h"
#include "../../lib/StartInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/json/JsonUtils.h"

namespace horizons
{
PlayLevel::PlayLevel(const JsonNode & node)
	: heroesPerTown(static_cast<int>(node["heroesPerTown"].Integer()))
	, secondArmy(node["secondArmy"].Float())
	, routeDays(static_cast<int>(node["routeDays"].Integer()))
	, followUps(static_cast<int>(node["followUps"].Integer()))
	, hallDays(node["hallDays"].Float())
	, caravanDays(static_cast<int>(node["caravanDays"].Integer()))
	, acceptRatio(node["acceptRatio"].Float())
	, playerRatio(node["playerRatio"].Float())
	, attackDays(node["attackDays"].Float())
	, lossShare(node["lossShare"].Float())
	, tournamentGuardRatio(node["tournamentGuardRatio"].Float())
	, tournamentRivalRatio(node["tournamentRivalRatio"].Float())
	, dwellingDays(static_cast<int>(node["dwellingDays"].Integer()))
	, tradesAhead(node["tradesAhead"].Bool())
	, urgentShare(node["urgentShare"].Float())
	, exposure(node["exposure"].Float())
	, waits(node["waits"].Bool())
	, blocksShooters(node["blocksShooters"].Bool())
	, heroActionShare(node["heroActionShare"].Float())
{
	for(const auto & step : node["heroTargets"].Vector())
		heroTargets[static_cast<int>(step["day"].Integer())] = static_cast<int>(step["heroes"].Integer());
}

int PlayLevel::heroTarget(int day, int towns) const
{
	const auto step = heroTargets.upper_bound(day);
	return (step == heroTargets.begin() ? 0 : std::prev(step)->second) + heroesPerTown * std::max(0, towns - 1);
}

PlayLevel readPlayLevel(const JsonNode & levels, EComputerPlay piece)
{
	JsonNode merged = levels[difficultyChoices::key(EComputerPlay::KING)];
	if(piece != EComputerPlay::KING)
		JsonUtils::mergeCopy(merged, levels[difficultyChoices::key(piece)]);
	return PlayLevel(merged);
}

const PlayLevel & playLevel(EComputerPlay piece)
{
	static const std::map<EComputerPlay,PlayLevel> levels = []
	{
		const JsonNode node(JsonPath::builtin("config/ai/horizons/play"));
		JsonUtils::validate(node, "vcmi:horizonsPlayLevels", "Computer play levels");
		std::map<EComputerPlay,PlayLevel> result;
		for(int number = 0; number < static_cast<int>(EComputerPlay::COUNT); ++number)
			result.emplace(static_cast<EComputerPlay>(number), readPlayLevel(node, static_cast<EComputerPlay>(number)));
		return result;
	}();
	return levels.at(piece);
}

EComputerPlay computerPlay(const CCallback & cb)
{
	return cb.getStartInfo()->getComputerPlay();
}

const PlayLevel & playLevel(const CCallback & cb)
{
	return playLevel(computerPlay(cb));
}
}
