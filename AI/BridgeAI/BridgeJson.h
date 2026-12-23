/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/int3.h"
#include "../../lib/json/JsonNode.h"
#include <optional>
#include <set>
#include <stdexcept>
#include <string>

class ResourceSet;
class MetaString;

namespace bridge
{
/// A command or question the bridge will not carry out. Its text goes back to the controller.
struct Refusal : std::runtime_error
{
	using std::runtime_error::runtime_error;
};

inline JsonNode number(int64_t value) { return JsonNode(value); }
inline JsonNode number(ObjectInstanceID id) { return JsonNode(static_cast<int64_t>(id.getNum())); }
JsonNode tile(const int3 & pos);
JsonNode tiles(const std::vector<int3> & positions);
/// Only the resources that are not zero.
JsonNode resources(const ResourceSet & set);
/// Identifier without the prefix of the base game.
std::string shortKey(const std::string & key);
std::string colour(PlayerColor player);
std::string text(const MetaString & message);

/// The node as one line of standard JSON. JsonNode's own compact form keeps line breaks between fields.
std::string oneLine(const JsonNode & node);
/// RFC 7396 merge patch that turns `before` into `after`; null removes a field.
/// An empty patch is returned as nullopt.
std::optional<JsonNode> mergePatch(const JsonNode & before, const JsonNode & after);
/// Identity of an observation for replays: 64-bit FNV-1a of its compact text.
std::string fingerprint(const std::string & compact);

/// Reads the fields of one request. Every field must be known, present when required and of the
/// stated type; done() refuses whatever was not asked for.
class Fields
{
	const JsonMap & values;
	std::set<std::string> read;
	const JsonNode * find(const std::string & name);
	const JsonNode & need(const std::string & name);
public:
	explicit Fields(const JsonNode & request, std::set<std::string> envelope = {});
	int integer(const std::string & name, int low, int high);
	std::optional<int> optionalInteger(const std::string & name, int low, int high);
	std::string string(const std::string & name);
	std::optional<std::string> optionalString(const std::string & name);
	bool flag(const std::string & name, bool fallback);
	int3 position(const std::string & name);
	std::optional<int3> optionalPosition(const std::string & name);
	std::vector<int3> positions(const std::string & name);
	ObjectInstanceID object(const std::string & name);
	std::optional<ObjectInstanceID> optionalObject(const std::string & name);
	const JsonVector & list(const std::string & name);
	void done() const;
};
}
