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
	void visitPlayerStartsTurn(PlayerStartsTurn & pack) override { watch.checkAtTurnStart(gs, pack.player); }
};

SightWatch::Stage SightWatch::configuredStage()
{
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

	const Source & known = before ? *before : *after;
	auto & grid = counts.at(known.team);
	const int3 size = grid.size();
	const int level = known.center.z;
	size_t changed = 0;

	const auto paint = [&](int x, const SightSpan & span, const SightSpan & except, int change)
	{
		const auto stretch = [&](int first, int last)
		{
			for(int y = first; y <= last; ++y)
			{
				auto & tile = grid[int3(x, y, level)];
				tile = static_cast<uint16_t>(tile + change);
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
	for(const auto * source : {&before, &after})
		if(*source)
		{
			left = std::min(left, (*source)->center.x - (*source)->radius);
			right = std::max(right, (*source)->center.x + (*source)->radius);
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

std::pair<SightWatch::Counts, SightWatch::Sources> SightWatch::count(const CGameState & gs)
{
	std::pair<Counts, Sources> result;
	const int3 size(gs.getMap().width, gs.getMap().height, gs.getMap().levels());
	for(const auto & team : gs.teams)
		result.first.emplace(team.first, MapTilesStorage<uint16_t>(size));
	for(const auto & player : gs.players)
		for(const auto * object : player.second.getOwnedObjects())
			if(const auto source = observe(gs, object))
			{
				replace(result.first, std::nullopt, source);
				result.second[object->id] = *source;
			}
	return result;
}

void SightWatch::start(const CGameState & gs, Stage requested)
{
	stage = requested;
	changedCounts = 0;
	counts.clear();
	sources.clear();
	if(active())
		std::tie(counts, sources) = count(gs);
}

size_t SightWatch::rebuild(const CGameState & gs)
{
	auto [freshCounts, freshSources] = count(gs);
	size_t different = 0;
	for(const auto & [team, fresh] : freshCounts)
	{
		const auto & followed = counts.at(team);
		if(followed.size() != fresh.size())
		{
			different += std::distance(fresh.begin(), fresh.end());
			continue;
		}
		different += std::inner_product(fresh.begin(), fresh.end(), followed.begin(), size_t(0), std::plus<>(), std::not_equal_to<>());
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
	counts = std::move(freshCounts);
	sources = std::move(freshSources);
	return different;
}

void SightWatch::follow(const CGameState & gs, CPackForClient & pack, bool bonusesChanged)
{
	SightWatchPackVisitor visitor(*this, gs);
	pack.visit(visitor);
	if(bonusesChanged)
		refreshHeroesAndTowns(gs);
}

void SightWatch::refresh(const CGameState & gs, ObjectInstanceID id)
{
	const auto after = observe(gs, gs.getObjInstance(id));
	const auto known = sources.find(id);
	const auto before = known == sources.end() ? std::nullopt : std::make_optional(known->second);
	if(before == after)
		return;
	changedCounts += replace(counts, before, after);
	if(after)
		sources[id] = *after;
	else
		sources.erase(id);
}

void SightWatch::refreshHeroesAndTowns(const CGameState & gs)
{
	for(const auto & player : gs.players)
	{
		for(const auto * hero : player.second.getHeroes())
			refresh(gs, hero->id);
		for(const auto * town : player.second.getTowns())
			refresh(gs, town->id);
	}
}

void SightWatch::checkAtTurnStart(const CGameState & gs, PlayerColor player)
{
	const size_t followed = changedCounts;
	changedCounts = 0;
	const size_t different = rebuild(gs);
	if(different)
		logGlobal->error("Sight watch: %d tile counts differed from a full rebuild before the turn of %s", different, player.toString());
	logGlobal->debug("Sight watch: turn of %s day %d, %d counter changes since the last turn start, %d objects watch, %d differences",
		player.toString(), gs.day, followed, sources.size(), different);
}

int SightWatch::watchers(TeamID team, const int3 & tile) const
{
	const auto grid = counts.find(team);
	return grid == counts.end() ? 0 : grid->second[tile];
}

bool SightWatch::isSeenNow(const CGameState & gs, TeamID team, const int3 & tile) const
{
	const auto known = gs.teams.find(team);
	if(known == gs.teams.end() || !gs.getMap().isInTheMap(tile) || !known->second.fogOfWarMap[tile])
		return false;
	return !active() || watchers(team, tile) > 0;
}

bool SightWatch::conceals(const CGameState & gs, const CGObjectInstance & object, const int3 & tile, PlayerColor player) const
{
	if(stage != Stage::CONCEAL || (object.ID != Obj::HERO && object.ID != Obj::BOAT))
		return false;
	const auto viewer = gs.players.find(player);
	if(viewer == gs.players.end())
		return false;
	const auto owner = gs.players.find(object.getOwner());
	if(owner != gs.players.end() && owner->second.team == viewer->second.team)
		return false;
	return !isSeenNow(gs, viewer->second.team, tile);
}
