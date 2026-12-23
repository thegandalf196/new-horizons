/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt.
 * Assets the memory cache gives up are released while their other owners keep using them.
 * No SDL, window, renderer or game data: the assets are stand-ins that notice being read
 * and released at the same moment.
 */
#include <atomic>
#include <cstddef>
#include <iostream>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

#include "../../clientsdl3/render/MemoryBudgetedCache.h"

namespace
{
void require(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}

/// Stands for an image: a source that stays, and variants the cache may ask it to drop.
/// Reading and releasing each take a few steps, as they do for a real image, and each
/// reports the other caught in the middle.
class WatchedAsset final : public ICacheableAsset
{
	static constexpr size_t variantBytes = 4096;

	mutable std::atomic<int> readers{0};
	std::atomic<bool> releasing{false};
	std::atomic<bool> variantsHeld{true};

public:
	static inline std::atomic<size_t> overlaps{0};
	static inline std::atomic<size_t> releases{0};

	size_t bytesUsed() const override
	{
		++readers;
		if(releasing)
			++overlaps;
		const size_t result = sizeof(WatchedAsset) + (variantsHeld ? variantBytes : 0);
		std::this_thread::yield();
		if(releasing)
			++overlaps;
		--readers;
		return result;
	}

	/// What a widget does with an image it owns: reads it, and builds its variants back
	void use()
	{
		bytesUsed();
		variantsHeld = true;
	}

	void releaseMemory() override
	{
		releasing = true;
		if(readers != 0)
			++overlaps;
		variantsHeld = false;
		std::this_thread::yield();
		if(readers != 0)
			++overlaps;
		releasing = false;
		++releases;
	}
};

/// One thread keeps loading and using assets under the lock, as the network thread does while
/// it builds windows; the other releases what the cache evicted, as the rendering thread does.
void releaseNeverMeetsAReader()
{
	constexpr size_t assetCount = 64;
	constexpr size_t rounds = 4000;

	std::mutex interfaceGuard;
	MemoryBudgetedCache<size_t> cache;

	// room for a handful of them, so nearly every store evicts another
	cache.setBudget(4 * 8192);

	// the other owners: an evicted asset is still alive and still in use
	std::vector<std::shared_ptr<WatchedAsset>> owned;
	for(size_t i = 0; i < assetCount; ++i)
		owned.push_back(std::make_shared<WatchedAsset>());

	std::atomic<size_t> usersRunning{2};

	const auto user = [&](size_t offset)
	{
		for(size_t round = 0; round < rounds; ++round)
		{
			const size_t index = (round * 7 + offset) % assetCount;

			std::scoped_lock lock(interfaceGuard);
			cache.store(index, owned[index]);
			owned[index]->use();
		}
		--usersRunning;
	};

	std::thread first(user, 0);
	std::thread second(user, 31);

	// the end of a frame: the lock is held, and handed in as proof
	const auto endOfFrame = [&]
	{
		std::scoped_lock frameLock(interfaceGuard);
		return cache.releaseEvicted(frameLock);
	};

	size_t released = 0;
	while(usersRunning != 0)
		released += endOfFrame();

	first.join();
	second.join();
	released += endOfFrame();

	require(released > rounds, "The budget must have forced evictions for this to mean anything");
	require(released == WatchedAsset::releases, "Every evicted asset is released exactly once");
	require(WatchedAsset::overlaps == 0, "An asset was released while its other owner was reading it");
}
}

int main()
{
	try
	{
		releaseNeverMeetsAReader();
		std::cout << "asset cache reclaim: passed\n";
		return 0;
	}
	catch(const std::exception & error)
	{
		std::cerr << "asset cache reclaim: " << error.what() << '\n';
		return 1;
	}
}
