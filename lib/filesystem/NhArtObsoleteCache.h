/* Removal of the artwork caches that older versions extracted, GPL-2.0-or-later. */
#pragma once

#include <chrono>

namespace nhart
{
/// Older versions extracted the artwork package to `new-horizons-art` in the game's cache directory, one
/// file per picture, and never removed it. Deletes the folders that are provably such a cache and keeps
/// everything else. Stops when the budget is used up and continues at the next start. Never throws.
DLL_LINKAGE void removeObsoleteArtCaches(const boost::filesystem::path & cacheRoot, std::chrono::milliseconds budget) noexcept;
}
