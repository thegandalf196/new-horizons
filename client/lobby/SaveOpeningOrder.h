/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/filesystem/ResourcePath.h"

#include <boost/algorithm/string/predicate.hpp>

#include <algorithm>
#include <ctime>
#include <string>
#include <tuple>
#include <vector>

/// Which save the list of saved games opens with.
namespace saveOpening
{
struct Save
{
	ResourcePath path;
	std::time_t lastWrite;
};

/// Saves in the order in which the list tries them: those of the given game first, and the newest before older ones.
/// `gameDirectory` is the directory of a game under "Saves/", with its closing slash; empty for no particular game.
inline std::vector<Save> inOrder(std::vector<Save> saves, const std::string & gameDirectory)
{
	const auto rank = [&gameDirectory](const Save & save)
	{
		const bool ofGame = !gameDirectory.empty() && boost::istarts_with(save.path.getName(), "Saves/" + gameDirectory);
		return std::make_tuple(ofGame, save.lastWrite, save.path.getName());
	};
	std::ranges::sort(saves, [&rank](const Save & lhs, const Save & rhs) { return rank(lhs) > rank(rhs); });
	return saves;
}
}
