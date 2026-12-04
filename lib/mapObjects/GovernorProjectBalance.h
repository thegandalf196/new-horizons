/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstddef>

class IGameInfoCallback;

namespace newHorizonsGovernors::detail
{
int balance(const IGameInfoCallback & callback, const char * key, int fallback);
int balanceAt(const IGameInfoCallback & callback, const char * key, size_t index, int fallback);
}
