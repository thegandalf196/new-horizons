/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroLevelDraws.h"
#include "GameRandomizer.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../ScopeGuard.h"

namespace
{
/// SplitMix64: neighbouring inputs give unrelated results.
uint64_t mixed(uint64_t state, uint64_t input)
{
	uint64_t value = (state ^ input) + 0x9e3779b97f4a7c15ULL;
	value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
	value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
	return value ^ (value >> 31);
}
}

int32_t heroLevelDraws::seed(int32_t heroSeed, Kind kind, HeroTypeID hero, int32_t level)
{
	uint64_t result = mixed(0, static_cast<uint32_t>(heroSeed));
	result = mixed(result, static_cast<uint8_t>(kind));
	result = mixed(result, static_cast<uint32_t>(hero.getNum()));
	result = mixed(result, static_cast<uint32_t>(level));
	return static_cast<int32_t>(result & 0x7fffffff);
}

int32_t GameRandomizer::heroLevelSeed(heroLevelDraws::Kind kind, const CGHeroInstance * hero, int32_t level) const
{
	return heroLevelDraws::seed(heroSeed, kind, hero->getHeroTypeID(), level);
}

GameRandomizer::HeroSkillRandomizer & GameRandomizer::heroStream(const CGHeroInstance * hero)
{
	const auto type = hero->getHeroTypeID();
	return heroSkillSeed.try_emplace(type, heroLevelDraws::seed(heroSeed, heroLevelDraws::Kind::STREAM, type, 0)).first->second;
}

void GameRandomizer::withHeroOfferSeed(const CGHeroInstance * hero, int32_t offerSeed, const std::function<void()> & generate)
{
	auto & stream = heroStream(hero).offer;
	stream.emplace(offerSeed);
	const auto restore = vstd::makeScopeGuard([&stream]() { stream.reset(); });
	generate();
}
