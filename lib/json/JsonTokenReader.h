/*
 * JsonTokenReader.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "JsonNode.h"
#include "JsonFormatException.h"

#include <boost/algorithm/string.hpp>
#include <cmath>
#include <sstream>
#include <string_view>

/// The token reader owns the cursor and diagnostics. Only the recursive
/// parser decides when tokens form an object, an array or a complete value.
class JsonTokenReader
{
protected:
	const JsonParsingSettings settings;

	std::string errors; // Contains description of all encountered errors
	std::string_view input; // Input data
	uint32_t lineCount; // Currently parsed line, starting from 1
	size_t lineStart; // Position of current line start
	size_t pos; // Current position of parser

	JsonTokenReader(const char * inputString, size_t stringSize, const JsonParsingSettings & settings);

	// Reads past the end yield '\0', which no JSON token accepts. The input is
	// not null-terminated, and checked iterators reject an index at its end.
	char at(size_t index) const { return index < input.size() ? input[index] : '\0'; }
	char current() const { return at(pos); }

	bool extractLiteral(std::string & literal);
	bool extractString(std::string & string);
	bool extractWhitespace(bool verbose = true);
	bool extractMemberKey(std::string & key, bool & overrideFlag);
	bool extractNumberSign(bool & negative);
	bool extractMantissa(si64 & integerPart, double & result, bool & isFloat);
	bool extractExponent(double & result, bool & isFloat);

	//Add error\warning message to list
	bool error(const std::string & message, bool warning = false);

private:
	bool extractEscaping(std::string & str);
};

inline JsonTokenReader::JsonTokenReader(const char * inputString, size_t stringSize, const JsonParsingSettings & settings)
	: settings(settings)
	, input(inputString, stringSize)
	, lineCount(1)
	, lineStart(0)
	, pos(0)
{
}

inline bool JsonTokenReader::extractWhitespace(bool verbose)
{
	//TODO: JSON5 - C-style multi-line comments
	//TODO: JSON5 - Additional white space characters are allowed

	while(true)
	{
		while(pos < input.size() && static_cast<ui8>(current()) <= ' ')
		{
			if(current() == '\n')
			{
				lineCount++;
				lineStart = pos + 1;
			}
			pos++;
		}

		if(pos >= input.size() || current() != '/')
			break;

		if(settings.mode == JsonParsingSettings::JsonFormatMode::JSON)
			error("Comments are not permitted in json!", true);

		pos++;
		if(pos == input.size())
			break;
		if(current() == '/')
			pos++;
		else
			error("Comments must consist of two slashes!", true);

		while(pos < input.size() && current() != '\n')
			pos++;
	}

	if(pos >= input.size() && verbose)
		return error("Unexpected end of file!");
	return true;
}

inline bool JsonTokenReader::extractEscaping(std::string & str)
{
	// TODO: support unicode escaping:
	// \u1234

	switch(current())
	{
		case '\r':
			if(settings.mode == JsonParsingSettings::JsonFormatMode::JSON5 && at(pos + 1) == '\n')
			{
				pos += 2;
				return true;
			}
			break;
		case '\n':
			if(settings.mode == JsonParsingSettings::JsonFormatMode::JSON5)
			{
				pos += 1;
				return true;
			}
			break;
		case '\"':
			str += '\"';
			pos++;
			return true;
		case '\\':
			str += '\\';
			pos++;
			return true;
		case 'b':
			str += '\b';
			pos++;
			return true;
		case 'f':
			str += '\f';
			pos++;
			return true;
		case 'n':
			str += '\n';
			pos++;
			return true;
		case 'r':
			str += '\r';
			pos++;
			return true;
		case 't':
			str += '\t';
			pos++;
			return true;
		case '/':
			str += '/';
			pos++;
			return true;
	}
	return error("Unknown escape sequence!", true);
}

inline bool JsonTokenReader::extractString(std::string & str)
{
	if(settings.mode < JsonParsingSettings::JsonFormatMode::JSON5)
	{
		if(current() != '\"')
			return error("String expected!");
	}
	else
	{
		if(current() != '\"' && current() != '\'')
			return error("String expected!");
	}

	char lineTerminator = current();
	pos++;

	size_t first = pos;

	while(pos != input.size())
	{
		if(current() == lineTerminator) // Correct end of string
		{
			str.append(&input[first], pos - first);
			pos++;
			return true;
		}
		else if(current() == '\\') // Escaping
		{
			str.append(&input[first], pos - first);
			pos++;
			if(pos == input.size())
				break;

			extractEscaping(str);
			first = pos;
		}
		else if(current() == '\n') // end-of-line
		{
			str.append(&input[first], pos - first);
			return error("Closing quote not found!", true);
		}
		else if(static_cast<unsigned char>(current()) < ' ') // control character
		{
			str.append(&input[first], pos - first);
			pos++;
			first = pos;
			error("Illegal character in the string!", true);
		}
		else
			pos++;
	}
	return error("Unterminated string!");
}

inline bool JsonTokenReader::extractLiteral(std::string & literal)
{
	while(pos < input.size())
	{
		bool isUpperCase = current() >= 'A' && current() <= 'Z';
		bool isLowerCase = current() >= 'a' && current() <= 'z';
		bool isNumber = current() >= '0' && current() <= '9';

		if(!isUpperCase && !isLowerCase && !isNumber)
			break;

		literal += current();
		pos++;
	}

	return true;
}

inline bool JsonTokenReader::extractMemberKey(std::string & key, bool & overrideFlag)
{
	if(settings.mode < JsonParsingSettings::JsonFormatMode::JSON5)
	{
		if(!extractString(key))
			return false;
	}
	else
	{
		if(current() == '\'' || current() == '\"')
		{
			if(!extractString(key))
				return false;
		}
		else
		{
			if(!extractLiteral(key))
				return false;
		}
	}

	if(key.find('#') != std::string::npos)
	{
		// split key string into actual key and meta-flags
		std::vector<std::string> keyAndFlags;
		boost::split(keyAndFlags, key, boost::is_any_of("#"));

		key = keyAndFlags[0];

		for(int i = 1; i < keyAndFlags.size(); i++)
		{
			if(keyAndFlags[i] == "override")
				overrideFlag = true;
			else
				error("Encountered unknown flag #" + keyAndFlags[i], true);
		}
	}
	return true;
}

inline bool JsonTokenReader::extractNumberSign(bool & negative)
{
	if(current() == '+')
	{
		if(settings.mode < JsonParsingSettings::JsonFormatMode::JSON5)
			error("Positive numbers should not have plus sign!", true);
		pos++;
	}
	else if(current() == '-')
	{
		pos++;
		negative = true;
	}

	if(current() < '0' || current() > '9')
	{
		if(current() != '.' && settings.mode < JsonParsingSettings::JsonFormatMode::JSON5)
			return error("Number expected!");
	}
	return true;
}

inline bool JsonTokenReader::extractMantissa(si64 & integerPart, double & result, bool & isFloat)
{
	//Extract integer part
	while(current() >= '0' && current() <= '9')
	{
		integerPart = integerPart * 10 + (current() - '0');
		pos++;
	}

	result = static_cast<double>(integerPart);

	if(current() == '.')
	{
		//extract fractional part
		isFloat = true;
		pos++;

		if(settings.mode < JsonParsingSettings::JsonFormatMode::JSON5 && (current() < '0' || current() > '9'))
			return error("Decimal part expected!");

		// largest integer a double still holds exactly
		static constexpr si64 maxExactMantissa = 1LL << 53;

		si64 mantissa = integerPart;
		int fractionDigits = 0;

		while(current() >= '0' && current() <= '9')
		{
			// once the mantissa is full, further digits can no longer change the resulting double
			if(mantissa <= (maxExactMantissa - 9) / 10)
			{
				mantissa = mantissa * 10 + (current() - '0');
				fractionDigits++;
			}
			pos++;
		}

		// scaling the digits back down in one step keeps the single rounding that gives the double
		// nearest to the written number - adding digit by digit lands an ULP off for values like 0.7
		result = static_cast<double>(mantissa) / std::pow(10, fractionDigits);
	}
	return true;
}

inline bool JsonTokenReader::extractExponent(double & result, bool & isFloat)
{
	if(current() == 'e')
	{
		//extract exponential part
		pos++;
		isFloat = true;
		bool powerNegative = false;
		double power = 0;

		if(current() == '-')
		{
			pos++;
			powerNegative = true;
		}
		else if(current() == '+')
		{
			pos++;
		}

		if(current() < '0' || current() > '9')
			return error("Exponential part expected!");

		while(current() >= '0' && current() <= '9')
		{
			power = power * 10 + (current() - '0');
			pos++;
		}

		if(powerNegative)
			power = -power;

		result *= std::pow(10, power);
	}
	return true;
}

inline bool JsonTokenReader::error(const std::string & message, bool warning)
{
	if(settings.strict)
		throw JsonFormatException(message);

	std::ostringstream stream;
	std::string type(warning ? " warning: " : " error: ");

	if(!errors.empty())
	{
		// only add the line breaks between error messages so we don't have a trailing line break
		stream << "\n";
	}
	stream << "At line " << lineCount << ", position " << pos - lineStart << type << message;
	errors += stream.str();

	return warning;
}
