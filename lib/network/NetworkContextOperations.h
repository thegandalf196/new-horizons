/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#pragma once

#include "NetworkInterface.h"
#include <cstddef>

namespace networkContextOperations
{
/// Execute Asio's thread-local context bookkeeping in the network library.
DLL_LINKAGE bool isRunningInThisThread(NetworkContext & context) noexcept;
DLL_LINKAGE std::size_t poll(NetworkContext & context);
}
