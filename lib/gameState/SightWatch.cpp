/*
 * SightWatch.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "SightWatch.h"

#include "CGameState.h"
#include "../CConfigHandler.h"
#include "../CPlayerState.h"
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapping/CMap.h"
#include "../networkPacks/NetPackVisitor.h"
#include "../networkPacks/PacksForClient.h"

namespace
{
/// Tiles a town watches on explored land, by its walls: none, Fort, Citadel, Castle.
constexpr std::array<int, 4> TOWN_WATCH = {7, 9, 11, 13};
/// A hero may uncover land further away than this, but does not keep watching it.
constexpr int HERO_WATCH_LIMIT = 13;
/// How far anything sees inside a dark area.
constexpr int DARK_WATCH = 2;

/// Inclusive range of tiles in one column of a disc; empty when last < first.
struct SightSpan
{
	int first = 0;
	int last = -1;
};

/// Same tiles as CGameInfoCallback::getTilesInRange: the rounded distance is at most the radius.
SightSpan sightSpan(const int3 & center, int radius, int x, int height)
{
	const int64_t dx = std::abs(x - center.x);
	if(dx > radius)
		return {};
	const int64_t room = static_cast<int64_t>(radius) * radius + radius - dx * dx;
	int reach = std::min(radius, static_cast<int>(std::sqrt(static_cast<double>(room))));
	while(static_cast<int64_t>(reach) * reach > room)
		--reach;
	while(reach < radius && static_cast<int64_t>(reach + 1) * (reach + 1) <= room)
		++reach;
	return {std::max(0, center.y - reach), std::min(height - 1, center.y + reach)};
}
}

/// Finds the objects whose watch a pack may have changed.
class SightWatchPackVisitor final : public ICPackVisitor
{
	SightWatch & watch;
	const CGameState & gs;

public:
	SightWatchPackVisitor(SightWatch & watch, const CGameState & gs)
		: watch(watch)
		, gs(gs)
	{}

	void visitTryMoveHero(TryMoveHero & pack) override { watch.refresh(gs, pack.id); }
	void visitChangeObjPos(ChangeObjPos & pack) override { watch.refresh(gs, pack.objid); }
	void visitNewObject(NewObject & pack) override { watch.refresh(gs, pack.newObject->id); }
	void visitRemoveObject(RemoveObject & pack) override { watch.refresh(gs, pack.objectID); }
	void visitSetObjectProperty(SetObjectProperty & pack) override
	{
		if(pack.what == ObjProperty::OWNER)
			watch.refresh(gs, pack.id);
	}
	void visitSetSecSkill(SetSecSkill & pack) override { watch.refresh(gs, pack.id); }
	void visitHeroLevelGained(HeroLevelGained & pack) override { watch.refresh(gs, pack.hero); }
	void visitHeroChoiceUpdate(HeroChoiceUpdate & pack) override { watch.refresh(gs, pack.hero); }
	void visitHeroPerkChosen(HeroPerkChosen & pack) override { watch.refresh(gs, pack.hero); }
	void visitHeroMasteryChosen(HeroMasteryChosen & pack) override { watch.refresh(gs, pack.hero); }
	void visitNewStructures(NewStructures & pack) override { watch.refresh(gs, pack.tid); }
	void visitRazeStructures(RazeStructures & pack) override { watch.refresh(gs, pack.tid); }
	void visitGiveHero(GiveHero & pack) override { watch.refresh(gs, pack.id); }
	void visitNewTurn(NewTurn & pack) override
	{
		watch.expire(gs);
		// An item put on yesterday begins to count at dawn, with no change of its bonuses.
		watch.bonusVersions.clear();
		watch.refreshChangedBonuses(gs);
	}
	void visitPlayerStartsTurn(PlayerStartsTurn & pack) override { watch.checkAtTurnStart(gs, pack.player); }
};

SightWatch::Stage SightWatch::configuredStage(bool fogOfWarRule)
{
	if(fogOfWarRule)
		return Stage::CONCEAL;
	switch(settings["newHorizons"]["sightWatchStage"].Integer())
	{
	case 1:
		return Stage::COUNT;
	case 2:
		return Stage::CONCEAL;
	default:
		return Stage::OFF;
	}
}

int SightWatch::watchRadius(const CGObjectInstance & object)
{
	const int sight = object.getSightRadius();
	if(object.ID == Obj::HERO)
		return std::min(sight, HERO_WATCH_LIMIT);
	const auto * town = dynamic_cast<const CGTownInstance *>(&object);
	if(!town)
		return sight;

	const int extraSight = sight - LIBRARY->engineSettings()->getInteger(EGameSettings::TOWNS_BASE_SCOUNTING_RANGE);
	return TOWN_WATCH.at(town->fortLevel()) + extraSight;
}

std::optional<SightWatch::Source> SightWatch::observe(const CGameState & gs, const CGObjectInstance * object)
{
	if(!object || !object->asOwnable())
		return std::nullopt;
	const auto player = gs.players.find(object->getOwner());
	if(player == gs.players.end())
		return std::nullopt;

	Source result;
	result.team = player->second.team;
	result.center = object->getSightCenter();
	// Beyond this radius a disc covers the whole map from any tile.
	result.radius = std::min(watchRadius(*object), gs.getMap().width + gs.getMap().height);
	if(result.radius < 0 || !gs.getMap().isInTheMap(result.center))
		return std::nullopt;
	return result;
}

size_t SightWatch::replace(Counts & counts, const std::optional<Source> & before, const std::optional<Source> & after)
{
	if(before == after)
		return 0;
	if(before && after && (before->team != after->team || before->center.z != after->center.z))
		return replace(counts, before, std::nullopt) + replace(counts, std::nullopt, after);

	const auto disc = [](const std::optional<Source> & source, int limit) -> std::optional<Disc>
	{
		if(!source)
			return std::nullopt;
		return Disc{source->center, std::min(source->radius, limit)};
	};
	constexpr int unlimited = std::numeric_limits<int>::max();
	auto & watched = counts.at(before ? before->team : after->team);
	return repaint(watched, &TileCounts::all, disc(before, unlimited), disc(after, unlimited))
		+ repaint(watched, &TileCounts::nearby, disc(before, DARK_WATCH), disc(after, DARK_WATCH));
}

size_t SightWatch::darken(Counts & counts, const DarkArea & area, bool dark)
{
	const std::optional<Disc> disc = Disc{area.center, area.radius};
	size_t changed = 0;
	for(auto & [team, watched] : counts)
		if(team != area.spared)
			changed += dark ? repaint(watched, &TileCounts::dark, std::nullopt, disc) : repaint(watched, &TileCounts::dark, disc, std::nullopt);
	return changed;
}

size_t SightWatch::repaint(TeamCounts & team, uint16_t TileCounts::* kind, const std::optional<Disc> & before, const std::optional<Disc> & after)
{
	if(before == after)
		return 0;
	const int3 size = team.tiles.size();
	const int level = before ? before->center.z : after->center.z;
	size_t changed = 0;
	const bool darkness = kind == &TileCounts::dark;

	const auto paint = [&](int x, const SightSpan & span, const SightSpan & except, int change)
	{
		const auto stretch = [&](int first, int last)
		{
			for(int y = first; y <= last; ++y)
			{
				const int3 position(x, y, level);
				auto & tile = team.tiles[position].*kind;
				tile = static_cast<uint16_t>(tile + change);
				if(darkness ? tile == 0 : change > 0 && tile == 1)
					team.cameIntoView.push_back(position); // The last darkness left, or the first watcher came.
				else if(darkness ? change > 0 && tile == 1 : tile == 0)
					team.wentOutOfView.push_back(position);
				++changed;
			}
		};
		if(except.last < except.first)
		{
			stretch(span.first, span.last);
			return;
		}
		stretch(span.first, std::min(span.last, except.first - 1));
		stretch(std::max(span.first, except.last + 1), span.last);
	};

	int left = size.x;
	int right = -1;
	for(const auto * disc : {&before, &after})
		if(*disc)
		{
			left = std::min(left, (*disc)->center.x - (*disc)->radius);
			right = std::max(right, (*disc)->center.x + (*disc)->radius);
		}
	for(int x = std::max(0, left); x <= std::min(size.x - 1, right); ++x)
	{
		const auto old = before ? sightSpan(before->center, before->radius, x, size.y) : SightSpan{};
		const auto now = after ? sightSpan(after->center, after->radius, x, size.y) : SightSpan{};
		paint(x, old, now, -1);
		paint(x, now, old, 1);
	}
	return changed;
}

std::pair<SightWatch::Counts, SightWatch::Sources> SightWatch::count(const CGameState & gs) const
{
	std::pair<Counts, Sources> result;
	const int3 size(gs.getMap().width, gs.getMap().height, gs.getMap().levels());
	for(const auto & team : gs.teams)
		result.first[team.first].tiles = MapTilesStorage<TileCounts>(size);
	for(const auto & player : gs.players)
		for(const auto * object : player.second.getOwnedObjects())
			if(const auto source = observe(gs, object))
			{
				replace(result.first, std::nullopt, source);
				result.second[object->id] = *source;
			}
	for(const auto & [watch, lastDay] : timedWatches)
		replace(result.first, std::nullopt, Source{watch.team, watch.center, watch.radius});
	for(const auto & [area, lastDay] : darkAreas)
		darken(result.first, area, true);
	for(auto & [team, watched] : result.first)
	{
		watched.cameIntoView.clear();
		watched.wentOutOfView.clear();
	}
	return result;
}

void SightWatch::start(const CGameState & gs, Stage requested)
{
	stage = requested;
	checked = settings["newHorizons"]["sightWatchCheck"].Bool();
	changedCounts = 0;
	++revision;
	counts.clear();
	sources.clear();
	bonusVersions.clear();
	if(active())
		std::tie(counts, sources) = count(gs);
}

void SightWatch::noteChanges(size_t changed)
{
	changedCounts += changed;
	if(changed)
		++revision;
}

size_t SightWatch::rebuild(const CGameState & gs)
{
	auto [freshCounts, freshSources] = count(gs);
	size_t different = 0;
	for(const auto & [team, fresh] : freshCounts)
	{
		const auto & followed = counts.at(team).tiles;
		if(followed.size() != fresh.tiles.size())
		{
			different += std::distance(fresh.tiles.begin(), fresh.tiles.end());
			continue;
		}
		different += std::inner_product(fresh.tiles.begin(), fresh.tiles.end(), followed.begin(), size_t(0), std::plus<>(), std::not_equal_to<>());
	}
	if(freshSources != sources)
	{
		// Names the missed change; the counts alone would only show where it happened.
		for(const auto & [id, source] : sources)
			if(!freshSources.contains(id))
				logGlobal->error("Sight watch: object %d no longer watches from %s", id.getNum(), source.center.toString());
		for(const auto & [id, fresh] : freshSources)
		{
			const auto followed = sources.find(id);
			if(followed == sources.end())
				logGlobal->error("Sight watch: object %d was not followed, it watches %d tiles around %s", id.getNum(), fresh.radius, fresh.center.toString());
			else if(followed->second != fresh)
				logGlobal->error("Sight watch: object %d was followed as team %d radius %d at %s, but is team %d radius %d at %s", id.getNum(),
					followed->second.team.getNum(), followed->second.radius, followed->second.center.toString(),
					fresh.team.getNum(), fresh.radius, fresh.center.toString());
		}
	}
	for(auto & [team, fresh] : freshCounts)
	{
		fresh.cameIntoView = std::move(counts.at(team).cameIntoView);
		fresh.wentOutOfView = std::move(counts.at(team).wentOutOfView);
	}
	counts = std::move(freshCounts);
	sources = std::move(freshSources);
	if(different)
		++revision;
	return different;
}

void SightWatch::follow(const CGameState & gs, CPackForClient & pack, bool bonusesChanged)
{
	SightWatchPackVisitor visitor(*this, gs);
	pack.visit(visitor);
	if(bonusesChanged)
		refreshChangedBonuses(gs);
}

void SightWatch::refresh(const CGameState & gs, ObjectInstanceID id)
{
	const auto after = observe(gs, gs.getObjInstance(id));
	const auto known = sources.find(id);
	const auto before = known == sources.end() ? std::nullopt : std::make_optional(known->second);
	if(before == after)
		return;
	noteChanges(replace(counts, before, after));
	if(after)
		sources[id] = *after;
	else
		sources.erase(id);
}

void SightWatch::refreshChangedBonuses(const CGameState & gs)
{
	const auto look = [&](const CGObjectInstance & object, const CBonusSystemNode & bonuses)
	{
		const int32_t version = bonuses.getTreeVersion();
		const auto [known, first] = bonusVersions.try_emplace(object.id, version);
		if(!first && known->second == version)
			return;
		known->second = version;
		refresh(gs, object.id);
	};
	for(const auto & player : gs.players)
	{
		for(const auto * hero : player.second.getHeroes())
			look(*hero, *hero);
		for(const auto * town : player.second.getTowns())
			look(*town, *town);
	}
}

void SightWatch::watchUntil(const TimedWatch & watch, int lastDay)
{
	const auto [known, first] = timedWatches.try_emplace(watch, lastDay);
	if(first && active())
		noteChanges(replace(counts, std::nullopt, Source{watch.team, watch.center, watch.radius}));
	known->second = std::max(known->second, lastDay);
}

void SightWatch::darkenUntil(const DarkArea & area, int lastDay)
{
	const auto [known, first] = darkAreas.try_emplace(area, lastDay);
	if(first && active())
		noteChanges(darken(counts, area, true));
	known->second = std::max(known->second, lastDay);
}

void SightWatch::expire(const CGameState & gs)
{
	const int today = static_cast<int>(gs.day);
	vstd::erase_if(timedWatches, [&](const auto & entry)
	{
		if(entry.second >= today)
			return false;
		noteChanges(replace(counts, Source{entry.first.team, entry.first.center, entry.first.radius}, std::nullopt));
		return true;
	});
	vstd::erase_if(darkAreas, [&](const auto & entry)
	{
		if(entry.second >= today)
			return false;
		noteChanges(darken(counts, entry.first, false));
		return true;
	});
}

void SightWatch::checkAtTurnStart(const CGameState & gs, PlayerColor player)
{
	if(!checked)
		return;
	const size_t followed = changedCounts;
	changedCounts = 0;
	const size_t different = rebuild(gs);
	if(different)
		logGlobal->error("Sight watch: %d tile counts differed from a full rebuild before the turn of %s", different, player.toString());
	logGlobal->debug("Sight watch: turn of %s day %d, %d counter changes since the last turn start, %d objects watch, %d differences",
		player.toString(), gs.day, followed, sources.size(), different);
}

const std::vector<int3> & SightWatch::cameIntoView(TeamID team) const
{
	return counts.at(team).cameIntoView;
}

const std::vector<int3> & SightWatch::wentOutOfView(TeamID team) const
{
	return counts.at(team).wentOutOfView;
}

void SightWatch::settle()
{
	for(auto & [team, watched] : counts)
	{
		watched.cameIntoView.clear();
		watched.wentOutOfView.clear();
	}
}

int SightWatch::watchers(TeamID team, const int3 & tile) const
{
	const auto grid = counts.find(team);
	return grid == counts.end() ? 0 : grid->second.tiles[tile].all;
}

int SightWatch::nearWatchers(TeamID team, const int3 & tile) const
{
	const auto grid = counts.find(team);
	return grid == counts.end() ? 0 : grid->second.tiles[tile].nearby;
}

bool SightWatch::isDark(TeamID team, const int3 & tile) const
{
	const auto grid = counts.find(team);
	return grid != counts.end() && grid->second.tiles[tile].dark > 0;
}

TeamSight SightWatch::sightOf(const CGameState & gs, TeamID team) const
{
	TeamSight sight;
	const auto known = gs.teams.find(team);
	if(known == gs.teams.end())
		return sight;
	sight.explored = &known->second.fogOfWarMap;
	if(active())
		sight.counts = &counts.at(team).tiles;
	return sight;
}

bool SightWatch::isSeenNow(const CGameState & gs, TeamID team, const int3 & tile) const
{
	return sightOf(gs, team).isSeenNow(tile);
}

bool TeamSight::knows(const int3 & tile) const
{
	if(!explored)
		return false;
	const auto & size = explored->size();
	return tile.x >= 0 && tile.y >= 0 && tile.z >= 0 && tile.x < size.x && tile.y < size.y && tile.z < size.z && (*explored)[tile];
}

bool TeamSight::isSeenNow(const int3 & tile) const
{
	if(!knows(tile))
		return false;
	if(!counts)
		return true;
	const auto & tileCounts = (*counts)[tile];
	return (tileCounts.dark ? tileCounts.nearby : tileCounts.all) > 0;
}

bool TeamSight::isRemembered(const int3 & tile) const
{
	return knows(tile) && !isSeenNow(tile);
}

bool SightWatch::conceals(const CGameState & gs, const CGObjectInstance & object, const int3 & tile, PlayerColor player) const
{
	if(stage != Stage::CONCEAL || (object.ID != Obj::HERO && object.ID != Obj::BOAT))
		return false;
	const auto viewer = gs.players.find(player);
	return viewer != gs.players.end() && conceals(gs, object, tile, viewer->second.team);
}

bool SightWatch::conceals(const CGameState & gs, const CGObjectInstance & object, const int3 & tile, TeamID viewer) const
{
	if(stage != Stage::CONCEAL || (object.ID != Obj::HERO && object.ID != Obj::BOAT))
		return false;
	const auto owner = gs.players.find(object.getOwner());
	if(owner != gs.players.end() && owner->second.team == viewer)
		return false;
	return !isSeenNow(gs, viewer, tile);
}
