/*
 * RememberedObjectsCheck.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "RememberedObjectsCheck.h"

#include "CGameState.h"
#include "RememberedMap.h"
#include "../CPlayerState.h"
#include "../mapObjects/CGObjectInstance.h"
#include "../mapObjects/ObjectTemplate.h"
#include "../mapping/CMap.h"
#include "../networkPacks/PacksForClient.h"
#include "../serializer/CMemorySerializer.h"

RememberedObjectsCheck::RememberedObjectsCheck(const CGameState & gs, const RememberedObjects & records)
{
	const auto pictures = livePictures(gs);
	for(const auto & entry : gs.teams)
	{
		const TeamID team = entry.first;
		for(const auto & [id, picture] : pictures)
		{
			if(RememberedObjects::isExplored(gs, team, picture))
				known[team].emplace(id, picture);
			if(RememberedObjects::isWatched(gs, team, picture))
				seen[team].insert(id);
		}
		for(const auto & [id, remembered] : records.differences(team))
		{
			known[team].erase(id);
			if(remembered)
				known[team].emplace(id, *remembered);
		}
	}
}

RememberedObjectsCheck::Pictures RememberedObjectsCheck::livePictures(const CGameState & gs)
{
	Pictures result;
	for(const auto * object : gs.getMap().getObjects())
		if(const auto picture = RememberedObjects::livePicture(gs, object->id))
			result.emplace(object->id, *picture);
	return result;
}

void RememberedObjectsCheck::follow(const CGameState & gs, const RememberedObjects & records)
{
	const auto pictures = livePictures(gs);
	for(const auto & entry : gs.teams)
	{
		const TeamID team = entry.first;
		auto & memory = known[team];
		auto & visible = seen[team];
		// What was in view just before the pack was seen to change, whatever the pack did to the sight itself.
		vstd::erase_if(memory, [&](const auto & remembered)
		{
			return visible.contains(remembered.first)
				|| records.isGlimpsed(gs, team, remembered.second)
				|| !RememberedObjects::isExplored(gs, team, remembered.second); // black again
		});
		const auto witnessed = std::exchange(visible, {});
		for(const auto & [id, picture] : pictures)
		{
			if(RememberedObjects::isWatched(gs, team, picture))
				visible.insert(id);
			if(records.isGlimpsed(gs, team, picture) || (witnessed.contains(id) && RememberedObjects::isExplored(gs, team, picture)))
				memory.insert_or_assign(id, picture);
		}
	}
}

size_t RememberedObjectsCheck::contentsOf(const CGObjectInstance & object)
{
	CMemorySerializer memory;
	memory.oser & &object;
	const auto bytes = memory.extractBuffer();
	return std::hash<std::string_view>()(std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
}

void RememberedObjectsCheck::followContents(const CGameState & gs, const CPackForClient & pack)
{
	const bool starts = dynamic_cast<const PlayerStartsTurn *>(&pack);
	const bool ends = dynamic_cast<const PlayerEndsTurn *>(&pack);
	std::map<ObjectInstanceID, size_t> live;
	const auto now = [&](const CGObjectInstance & object)
	{
		const auto known = live.find(object.id);
		return known != live.end() ? known->second : live.emplace(object.id, contentsOf(object)).first->second;
	};
	for(auto & [team, visible] : seen)
	{
		auto & before = contents[team];
		// In view until this pack or still: the team knows all of it.
		for(const auto id : visible)
			before.erase(id);
		if(!starts && !ends)
			continue;
		for(const auto * object : gs.getMap().getObjects())
		{
			if(!object->isVisitable() || object->ID == Obj::MONSTER || visible.contains(object->id))
				continue;
			const auto picture = RememberedObjects::livePicture(gs, object->id);
			if(!picture || !RememberedObjects::isExplored(gs, team, *picture))
				continue;
			const auto known = before.find(object->id);
			if(ends && known != before.end() && gs.rememberedObjects.mapOf(team).getObjInstance(object->id) == object && known->second != now(*object))
			{
				++secretsTold;
				logGlobal->error("Remembered objects: team %d is told what happened out of sight to object %d of type %d at %s",
					team.getNum(), object->id.getNum(), object->ID.getNum(), object->anchorPos().toString());
			}
			if(starts)
				before[object->id] = now(*object);
		}
	}
}

size_t RememberedObjectsCheck::compare(const CGameState & gs, const RememberedObjects & records) const
{
	const auto pictures = livePictures(gs);
	size_t different = secretsTold;
	for(const auto & [team, memory] : known)
	{
		const auto & changed = records.differences(team);
		std::set<ObjectInstanceID> ids;
		for(const auto * objects : {&pictures, &memory})
			for(const auto & entry : *objects)
				ids.insert(entry.first);
		for(const auto & entry : changed)
			ids.insert(entry.first);

		for(const auto id : ids)
		{
			const auto expected = memory.find(id);
			const auto live = pictures.find(id);
			const auto record = changed.find(id);
			RememberedObjects::Picture remembered;
			if(record != changed.end())
				remembered = record->second;
			else if(live != pictures.end() && RememberedObjects::isExplored(gs, team, live->second))
				remembered = live->second;

			if(expected == memory.end() ? !remembered : remembered == expected->second)
				continue;
			++different;
			const auto describe = [](const ObjectPicture * picture)
			{
				return picture ? "type " + std::to_string(picture->type.getNum()) + " at " + picture->anchor.toString() + " of " + picture->owner.toString() : std::string("nothing");
			};
			logGlobal->error("Remembered objects: team %d should remember of object %d %s, but remembers %s", team.getNum(), id.getNum(),
				describe(expected == memory.end() ? nullptr : &expected->second), describe(remembered ? &*remembered : nullptr));
		}
	}
	return different;
}
