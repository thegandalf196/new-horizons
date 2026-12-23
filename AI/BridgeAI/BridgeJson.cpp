/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BridgeJson.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/ResourceSet.h"
#include "../../lib/texts/MetaString.h"

namespace bridge
{
JsonNode tile(const int3 & pos)
{
	JsonNode node;
	for(const int value : {pos.x, pos.y, pos.z})
		node.Vector().push_back(number(int64_t{value}));
	return node;
}

JsonNode tiles(const std::vector<int3> & positions)
{
	JsonNode node;
	node.setType(JsonNode::JsonType::DATA_VECTOR);
	for(const auto & pos : positions)
		node.Vector().push_back(tile(pos));
	return node;
}

JsonNode resources(const ResourceSet & set)
{
	JsonNode node;
	node.setType(JsonNode::JsonType::DATA_STRUCT);
	for(size_t index = 0; index < set.size(); ++index)
		if(const auto amount = set[index])
			node[shortKey(GameResID::encode(static_cast<si32>(index)))] = number(int64_t{amount});
	return node;
}

std::string shortKey(const std::string & key)
{
	return key.starts_with("core:") ? key.substr(5) : key;
}

std::string colour(PlayerColor player)
{
	return player.isValidPlayer() ? player.toString() : "neutral";
}

std::string text(const MetaString & message)
{
	return message.toString(LIBRARY->staticTexts());
}

std::optional<JsonNode> mergePatch(const JsonNode & before, const JsonNode & after)
{
	if(before == after)
		return std::nullopt;
	if(!before.isStruct() || !after.isStruct())
		return after;
	JsonNode patch;
	patch.setType(JsonNode::JsonType::DATA_STRUCT);
	for(const auto & [name, value] : before.Struct())
		if(!after.Struct().contains(name))
			patch[name] = JsonNode();
	for(const auto & [name, value] : after.Struct())
	{
		const auto old = before.Struct().find(name);
		if(old == before.Struct().end())
			patch[name] = value;
		else if(auto inner = mergePatch(old->second, value))
			patch[name] = std::move(*inner);
	}
	if(patch.Struct().empty())
		return std::nullopt;
	return patch;
}

namespace
{
void write(std::string & out, const std::string & words)
{
	out += '"';
	for(const char letter : words)
	{
		if(letter == '"' || letter == '\\')
			(out += '\\') += letter;
		else if(static_cast<unsigned char>(letter) < 0x20)
			out += boost::str(boost::format("\\u%04x") % static_cast<int>(letter));
		else
			out += letter;
	}
	out += '"';
}

void write(std::string & out, const JsonNode & node)
{
	const char * separator = "";
	switch(node.getType())
	{
	case JsonNode::JsonType::DATA_NULL:
		out += "null";
		break;
	case JsonNode::JsonType::DATA_BOOL:
		out += node.Bool() ? "true" : "false";
		break;
	case JsonNode::JsonType::DATA_INTEGER:
		out += std::to_string(node.Integer());
		break;
	case JsonNode::JsonType::DATA_FLOAT:
		out += boost::str(boost::format("%.10g") % node.Float());
		break;
	case JsonNode::JsonType::DATA_STRING:
		write(out, node.String());
		break;
	case JsonNode::JsonType::DATA_VECTOR:
		out += '[';
		for(const auto & entry : node.Vector())
		{
			out += std::exchange(separator, ",");
			write(out, entry);
		}
		out += ']';
		break;
	case JsonNode::JsonType::DATA_STRUCT:
		out += '{';
		for(const auto & [name, entry] : node.Struct())
		{
			out += std::exchange(separator, ",");
			write(out, name);
			out += ':';
			write(out, entry);
		}
		out += '}';
		break;
	}
}
}

std::string oneLine(const JsonNode & node)
{
	std::string out;
	write(out, node);
	return out;
}

std::string fingerprint(const std::string & compact)
{
	uint64_t hash = 14695981039346656037ull;
	for(const char letter : compact)
	{
		hash ^= static_cast<unsigned char>(letter);
		hash *= 1099511628211ull;
	}
	std::string digits(16, '0');
	for(size_t index = digits.size(); index > 0; --index, hash >>= 4)
		digits[index - 1] = "0123456789abcdef"[hash & 15];
	return digits;
}

Fields::Fields(const JsonNode & request, std::set<std::string> envelope)
	: values(request.Struct())
	, read(std::move(envelope))
{
}

const JsonNode * Fields::find(const std::string & name)
{
	read.insert(name);
	const auto found = values.find(name);
	return found == values.end() || found->second.isNull() ? nullptr : &found->second;
}

const JsonNode & Fields::need(const std::string & name)
{
	if(const auto * node = find(name))
		return *node;
	throw Refusal("missing field '" + name + "'");
}

std::optional<int> Fields::optionalInteger(const std::string & name, int low, int high)
{
	const auto * node = find(name);
	if(!node)
		return std::nullopt;
	if(node->getType() != JsonNode::JsonType::DATA_INTEGER)
		throw Refusal("field '" + name + "' must be a whole number");
	const auto value = node->Integer();
	if(value < low || value > high)
		throw Refusal("field '" + name + "' must be from " + std::to_string(low) + " to " + std::to_string(high));
	return static_cast<int>(value);
}

int Fields::integer(const std::string & name, int low, int high)
{
	need(name);
	return *optionalInteger(name, low, high);
}

std::optional<std::string> Fields::optionalString(const std::string & name)
{
	const auto * node = find(name);
	if(!node)
		return std::nullopt;
	if(!node->isString() || node->String().empty() || node->String().size() > 200)
		throw Refusal("field '" + name + "' must be a short text");
	return node->String();
}

std::string Fields::string(const std::string & name)
{
	need(name);
	return *optionalString(name);
}

bool Fields::flag(const std::string & name, bool fallback)
{
	const auto * node = find(name);
	if(!node)
		return fallback;
	if(!node->isBool())
		throw Refusal("field '" + name + "' must be true or false");
	return node->Bool();
}

namespace
{
int3 readTile(const std::string & name, const JsonNode & node)
{
	if(!node.isVector() || node.Vector().size() != 3)
		throw Refusal("field '" + name + "' must be a tile [x,y,level]");
	std::array<int, 3> values{};
	for(size_t index = 0; index < values.size(); ++index)
	{
		const auto & value = node.Vector()[index];
		if(value.getType() != JsonNode::JsonType::DATA_INTEGER || value.Integer() < 0 || value.Integer() > 10000)
			throw Refusal("field '" + name + "' must be a tile [x,y,level]");
		values[index] = static_cast<int>(value.Integer());
	}
	return int3(values[0], values[1], values[2]);
}
}

std::optional<int3> Fields::optionalPosition(const std::string & name)
{
	const auto * node = find(name);
	return node ? std::optional(readTile(name, *node)) : std::nullopt;
}

int3 Fields::position(const std::string & name)
{
	return readTile(name, need(name));
}

const JsonVector & Fields::list(const std::string & name)
{
	const auto & node = need(name);
	if(!node.isVector() || node.Vector().empty() || node.Vector().size() > 256)
		throw Refusal("field '" + name + "' must be a list of 1 to 256 entries");
	return node.Vector();
}

std::vector<int3> Fields::positions(const std::string & name)
{
	std::vector<int3> result;
	if(!find(name))
		return result;
	for(const auto & node : list(name))
		result.push_back(readTile(name, node));
	return result;
}

std::optional<ObjectInstanceID> Fields::optionalObject(const std::string & name)
{
	const auto value = optionalInteger(name, 0, std::numeric_limits<int>::max());
	return value ? std::optional(ObjectInstanceID(*value)) : std::nullopt;
}

ObjectInstanceID Fields::object(const std::string & name)
{
	need(name);
	return *optionalObject(name);
}

void Fields::done() const
{
	for(const auto & [name, value] : values)
		if(!read.contains(name))
			throw Refusal("unknown field '" + name + "'");
}
}
