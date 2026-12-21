/*
 * CrashLocation.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <cstddef>
#include <cstdint>

/// Names code addresses as "module+0xOFFSET" for the crash handlers. The offset
/// is relative to the module's load address, so it is the same on every machine
/// and resolves against that build's symbols without any being loaded here.
/// Everything writes into caller-owned buffers: no allocation, no locks of ours.
namespace crashLocation
{
/// Longest text one frame needs, including the terminator.
inline constexpr std::size_t FRAME_TEXT = 96;
/// Frames of a logged stack; more adds little and makes the record long.
inline constexpr std::size_t MAX_FRAMES = 24;
inline constexpr std::size_t STACK_TEXT = FRAME_TEXT * MAX_FRAMES;

/// File name of `path` without its directories (either slash); never null.
DLL_LINKAGE const char * baseName(const char * path);

/// Writes "name+0x1a2b" where name is the file name of `modulePath`. Without a
/// module the absolute address is written as "0x00007ff6...". Returns the length.
DLL_LINKAGE std::size_t formatFrame(char * out, std::size_t capacity, const char * modulePath, std::uint64_t offset);

/// Looks up the loaded module that holds `address` and writes its frame text.
DLL_LINKAGE std::size_t describeAddress(const void * address, char * out, std::size_t capacity);

/// Writes the frames separated by single spaces, innermost first.
DLL_LINKAGE std::size_t describeStack(const void * const * frames, std::size_t count, char * out, std::size_t capacity);
}
