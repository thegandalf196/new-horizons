/*
 * CrashLocation.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CrashLocation.h"

#include <cstdio>

#ifdef VCMI_WINDOWS
#include <windows.h>
#elif !defined(VCMI_ANDROID) && !defined(VCMI_IOS)
#include <dlfcn.h>
#define NH_CRASH_LOCATION_DLADDR
#endif

namespace crashLocation
{
const char * baseName(const char * path)
{
	if(!path)
		return "";
	const char * name = path;
	for(const char * at = path; *at; ++at)
		if(*at == '/' || *at == '\\')
			name = at + 1;
	return name;
}

std::size_t formatFrame(char * out, std::size_t capacity, const char * modulePath, std::uint64_t offset)
{
	if(!out || capacity == 0)
		return 0;
	const char * name = baseName(modulePath);
	const int written = *name
		? std::snprintf(out, capacity, "%.64s+0x%llx", name, static_cast<unsigned long long>(offset))
		: std::snprintf(out, capacity, "0x%016llx", static_cast<unsigned long long>(offset));
	if(written < 0)
	{
		out[0] = '\0';
		return 0;
	}
	return static_cast<std::size_t>(written) < capacity ? static_cast<std::size_t>(written) : capacity - 1;
}

std::size_t describeAddress(const void * address, char * out, std::size_t capacity)
{
	const auto value = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(address));
#ifdef VCMI_WINDOWS
	HMODULE module = nullptr;
	char path[MAX_PATH + 1] = {};
	if(address && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			static_cast<LPCSTR>(address), &module) && module && GetModuleFileNameA(module, path, MAX_PATH) != 0)
		return formatFrame(out, capacity, path, value - static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(module)));
#elif defined(NH_CRASH_LOCATION_DLADDR)
	Dl_info info = {};
	if(address && dladdr(address, &info) != 0 && info.dli_fname && info.dli_fbase)
		return formatFrame(out, capacity, info.dli_fname,
			value - static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(info.dli_fbase)));
#endif
	return formatFrame(out, capacity, nullptr, value);
}

std::size_t describeStack(const void * const * frames, std::size_t count, char * out, std::size_t capacity)
{
	if(!out || capacity == 0)
		return 0;
	out[0] = '\0';
	std::size_t length = 0;
	for(std::size_t i = 0; i < count && i < MAX_FRAMES && length + FRAME_TEXT + 1 < capacity; ++i)
	{
		if(i != 0)
			out[length++] = ' ';
		length += describeAddress(frames[i], out + length, capacity - length);
	}
	return length;
}
}
