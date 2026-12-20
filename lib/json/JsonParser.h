/*
 * JsonParser.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "JsonTokenReader.h"

//Internal class for string -> JsonNode conversion
class JsonParser : private JsonTokenReader
{
	uint32_t currentDepth;

	using JsonTokenReader::extractString;
	bool extractAndCompareLiteral(const std::string & expectedLiteral);
	bool extractSeparator();
	bool extractElement(JsonNode & node, char terminator);

	//Methods for extracting JSON data
	bool extractArray(JsonNode & node);
	bool extractFalse(JsonNode & node);
	bool extractFloat(JsonNode & node);
	bool extractNull(JsonNode & node);
	bool extractString(JsonNode & node);
	bool extractStruct(JsonNode & node);
	bool extractTrue(JsonNode & node);
	bool extractValue(JsonNode & node);

public:
	JsonParser(const std::byte * inputString, size_t stringSize, const JsonParsingSettings & settings);
	JsonParser(const char * inputString, size_t stringSize, const JsonParsingSettings & settings);

	/// do actual parsing. filename is name of file that will printed to console if any errors were found
	JsonNode parse(const std::string & fileName);

	/// returns true if parsing was successful
	bool isValid();
};
