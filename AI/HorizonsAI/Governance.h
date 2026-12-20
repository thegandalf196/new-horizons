/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <optional>

class CCallback;

namespace horizons
{
DLL_LINKAGE std::optional<int> administerGovernors(CCallback & callback);
}
