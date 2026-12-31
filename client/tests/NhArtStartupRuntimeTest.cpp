/*
 * CPU-only NHART startup probe, part of New Horizons.
 * GPL-2.0-or-later; see license.txt. Never initializes SDL or GameLibrary and writes no files.
 */
#include "../../lib/StdInc.h"
#include "../../lib/filesystem/CNhArtLoader.h"
#include "../../lib/filesystem/CInputStream.h"
#include "../../lib/filesystem/NhArtSha256.h"

#include <charconv>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string_view>

namespace
{
using Bytes = std::vector<ui8>;
using Clock = std::chrono::steady_clock;

void require(bool valid, const std::string & message)
{
	if(!valid)
		throw std::runtime_error(message);
}

auto milliseconds(Clock::time_point start)
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
}

std::string digest(const std::string & text)
{
	return nhart::hex(nhart::sha256(std::span<const ui8>(reinterpret_cast<const ui8 *>(text.data()), text.size())));
}

void checkKnownVectors()
{
	require(digest("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "Empty SHA256 vector");
	require(digest("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "ABC SHA256 vector");
	require(digest("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")
		== "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "Multi-block SHA256 vector");
	const std::string million(1000000, 'a');
	require(digest(million) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "Million-a SHA256 vector");
	std::istringstream stream(million);
	require(nhart::hex(nhart::sha256(stream, million.size())) == digest(million), "Stream SHA256 vector");
}

/// Compares every payload with the package bytes at the offset its index gives. The index is read here
/// again, so the loader is not compared with itself. Returns the number of compared payloads.
size_t compareAll(const CNhArtLoader & loader, const std::string & mountPoint, const Bytes & pack)
{
	const auto number = [&pack](size_t at, size_t width)
	{
		ui64 value = 0;
		for(size_t i = 0; i < width; ++i)
			value |= static_cast<ui64>(pack.at(at + i)) << (8 * i);
		return static_cast<size_t>(value);
	};
	size_t compared = 0;
	size_t at = number(16, 8);
	for(size_t left = number(24, 8); left > 0; --left)
	{
		const auto nameSize = number(at, 4);
		const auto offset = number(at + 8, 8);
		const auto size = number(at + 16, 8);
		const std::string name(pack.begin() + at + 56, pack.begin() + at + 56 + nameSize);
		at += 56 + nameSize;
		const ResourcePath resource(mountPoint + name);
		if(name == ".nhart/manifest.json")
		{
			require(!loader.existsResource(resource), "Metadata became a game resource");
			continue;
		}
		const auto [bytes, length] = loader.load(resource)->readAll();
		require(static_cast<size_t>(length) == size && std::equal(bytes.get(), bytes.get() + length, pack.begin() + offset),
			"A loaded payload differs from the package");
		++compared;
	}
	return compared;
}
}

int main(int argc, char ** argv)
{
	if(argc != 7 || std::string(argv[1]) != "--pack" || std::string(argv[3]) != "--expected-pack-sha256"
		|| std::string(argv[5]) != "--expected-resources")
	{
		std::cerr << "Usage: nhArtStartupRuntimeTest --pack NewHorizons.nhart"
			<< " --expected-pack-sha256 HEX64 --expected-resources POSITIVE-COUNT\n";
		return 2;
	}
	std::string phase = "arguments";
	try
	{
		const std::string expectedDigest = argv[4];
		const std::string countArgument = argv[6];
		size_t expectedResources = 0;
		const auto parsed = std::from_chars(countArgument.data(), countArgument.data() + countArgument.size(), expectedResources);
		require(parsed.ec == std::errc() && parsed.ptr == countArgument.data() + countArgument.size() && expectedResources > 0,
			"Invalid expected payload count");
		const auto path = boost::filesystem::canonical(boost::filesystem::path(argv[2]));
		phase = "known-sha-vectors";
		checkKnownVectors();

		phase = "committed-pack-pin";
		std::ifstream input(path.string(), std::ios::binary);
		const Bytes pack((std::istreambuf_iterator<char>(input)), {});
		require(nhart::hex(nhart::sha256(pack)) == expectedDigest, "Unexpected committed pack");

		phase = "verified-mounts";
		auto start = Clock::now();
		const CNhArtLoader builtin("", path);
		std::cout << "First mount, every payload verified: " << milliseconds(start) << " ms\n";
		start = Clock::now();
		const CNhArtLoader mod("MODS/NEW-HORIZONS/", path);
		std::cout << "Second mount of the same package: " << milliseconds(start) << " ms\n";

		phase = "all-resource-parity";
		start = Clock::now();
		require(compareAll(builtin, "", pack) == expectedResources, "Unexpected committed resource count");
		std::cout << "All payloads read and compared: " << milliseconds(start) << " ms\n";
		require(compareAll(mod, "MODS/NEW-HORIZONS/", pack) == expectedResources, "Mod-scope resource count");
		std::cout << "PASS: SHA256 vectors; " << expectedResources << " resources; both scopes\n";
		return 0;
	}
	catch(const std::exception &)
	{
		// Exceptions can contain absolute caller paths; the public CI log names only the phase.
		std::cerr << "FAIL during " << phase << '\n';
		return 1;
	}
}
