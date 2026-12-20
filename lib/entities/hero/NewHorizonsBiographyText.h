/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <string>
#include <string_view>

namespace newHorizonsHeroes
{
/// Adapt inherited English class titles without importing original biographies.
inline std::string inheritedBiographyText(std::string text, bool enabled, std::string_view language)
{
	if(!enabled || language != "english")
		return text;

	const auto wordCharacter = [](unsigned char character)
	{
		return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z')
			|| (character >= '0' && character <= '9') || character == '_' || character >= 128;
	};
	for(std::size_t position = 0; (position = text.find("Ranger", position)) != std::string::npos;)
	{
		const std::size_t length = text.compare(position, 7, "Rangers") == 0 ? 7 : 6;
		const std::size_t end = position + length;
		const bool apostrophe = text.compare(end, 3, "\xE2\x80\x99") == 0;
		if((position == 0 || !wordCharacter(static_cast<unsigned char>(text[position - 1])))
			&& (end == text.size() || apostrophe || !wordCharacter(static_cast<unsigned char>(text[end]))))
		{
			text.replace(position, 6, "Warden");
		}
		position = end;
	}
	return text;
}
}
