/*
 * TextColorTag.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include <string>

namespace textColorTag
{
/// What stands between the opening brace at `brace` and a '|', as in {#D69668|text}; empty when the enclosed
/// text has no '|' of its own. A regular expression is no help here: with MSVC its ^ also matches after every
/// line break, so {Volley} took the color of a later line and the text lost its line break.
inline std::string at(const std::string & text, size_t brace)
{
	const auto end = text.find_first_of("|{}\n", brace + 1);
	if(end == std::string::npos || text[end] != '|')
		return {};
	return text.substr(brace + 1, end - brace - 1);
}
}
