/*
 * WorldWriteChecks.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <unordered_set>

class JsonNode;
class CMap;

/// Remembers which captured documents one check has already read. Heroes share
/// immutable captured documents, so a check that depends only on the document
/// needs to read each of them once, not once for every hero that holds it.
/// Only for the duration of one check: documents are told apart by address.
class CheckedRuleDocuments final
{
	std::unordered_set<const JsonNode *> known;
public:
	bool isNew(const JsonNode & document) { return known.insert(&document).second; }
};

/// What the world already checked in the write that is under way.
struct WorldWriteChecks
{
	/// The map whose rules, specialties, heroes and bonuses the world checked.
	const CMap * map = nullptr;
	CheckedRuleDocuments heroMagic;
};

/// Marks a writer as writing one checked world. Without this mark, a map and
/// every hero check themselves in full.
template<typename Handler>
class WorldWriteScope final
{
	Handler & handler;
	WorldWriteChecks checks;
	WorldWriteChecks * previous = nullptr;
public:
	WorldWriteScope(Handler & handler, const CMap * map)
		: handler(handler)
	{
		checks.map = map;
		if constexpr(requires { handler.worldChecks; })
		{
			previous = handler.worldChecks;
			handler.worldChecks = &checks;
		}
	}
	~WorldWriteScope()
	{
		if constexpr(requires { handler.worldChecks; })
			handler.worldChecks = previous;
	}
	WorldWriteScope(const WorldWriteScope &) = delete;
	WorldWriteScope & operator=(const WorldWriteScope &) = delete;
};

/// Did the world that is being written already check this map?
template<typename Handler>
bool worldCheckedMap(const Handler & handler, const CMap & map)
{
	if constexpr(requires { handler.worldChecks; })
		return handler.worldChecks && handler.worldChecks->map == &map;
	else
		return false;
}

/// Must the magic rules of a hero still be checked in this write?
template<typename Handler>
bool heroMagicNeedsCheck(Handler & handler, const JsonNode & rules)
{
	if constexpr(requires { handler.worldChecks; })
		return !handler.worldChecks || handler.worldChecks->heroMagic.isNew(rules);
	else
		return true;
}
