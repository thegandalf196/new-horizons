/*
 * StatusBarText.h, part of VCMI / New Horizons
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <string>

namespace statusBarText
{
/// The status bar draws one line and gives a line break no width, so the texts around
/// a break would run together. Every run of breaks becomes one space.
inline std::string singleLine(const std::string & text)
{
	std::string result;
	for(const char symbol : text)
	{
		if(symbol != '\n' && symbol != '\r')
			result += symbol;
		else if(!result.empty() && result.back() != ' ')
			result += ' ';
	}
	while(!result.empty() && result.back() == ' ')
		result.pop_back();
	return result;
}

/// The heading of a help text of several paragraphs, without its highlight marks:
/// the part that belongs in the status bar, while the right click shows the whole text.
inline std::string heading(const std::string & help)
{
	std::string result;
	for(const char symbol : help.substr(0, help.find('\n')))
		if(symbol != '{' && symbol != '}')
			result += symbol;
	return result;
}
}
