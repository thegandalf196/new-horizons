/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../int3.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

class CGameState;
class CGDwelling;
class CGTownInstance;
class CStackInstance;
class IGameSettings;

namespace caravans
{
inline constexpr int DEFAULT_DAILY_MOVEMENT = 1500;

struct Settings
{
	bool enabled = true;
	int32_t dailyMovement = DEFAULT_DAILY_MOVEMENT;

	bool operator==(const Settings &) const = default;

	template<typename Handler> void serialize(Handler & h)
	{
		h & enabled & dailyMovement;
	}
};

struct TravelEstimate
{
	int days;
	uint64_t movementCost;
};

struct CargoStack
{
	CreatureID creature;
	int32_t count;
	// Requires its own slot to retain equipment or exported stack-local traits.
	bool equipped = false;
};

enum class Status : uint8_t { Travelling, Blocked, AwaitingRedirection, AwaitingGarrisonSpace };
enum class Action : uint8_t { Recruit, Transfer, Redirect };
enum class Update : uint8_t { Recruit, Transfer, Move, Deliver };

struct Journey
{
	uint32_t id = 0;
	PlayerColor owner = PlayerColor::NEUTRAL;
	ObjectInstanceID origin = ObjectInstanceID::NONE;
	ObjectInstanceID destination = ObjectInstanceID::NONE;
	PlayerColor destinationOwner = PlayerColor::NEUTRAL;
	std::string originName;
	int3 position;
	Status status = Status::Travelling;
	int remainingDays = -1;
	uint32_t travelled = 0;
	uint64_t revision = 1;

	bool operator==(const Journey &) const = default;

	template<typename Handler> void serialize(Handler & h)
	{
		h & id & owner & origin & destination & destinationOwner & originName;
		h & position & status & remainingDays & travelled;
		// Encode both halves through the supported 32-bit integer codec.
		uint32_t low = 0;
		uint32_t high = 0;
		if(h.saving)
		{
			low = static_cast<uint32_t>(revision);
			high = static_cast<uint32_t>(revision >> 32);
		}
		h & low & high;
		if(!h.saving)
			revision = (uint64_t{high} << 32) | uint64_t{low};
	}
};

struct DLL_LINKAGE Caravan : Journey
{
	// Detached stacks retain their experience, training and equipment while in transit.
	std::vector<std::unique_ptr<CStackInstance>> cargo;

	Caravan();
	~Caravan();
	Caravan(Caravan &&) noexcept;
	Caravan & operator=(Caravan &&) noexcept;

	template<typename Handler> void serialize(Handler & h)
	{
		h & static_cast<Journey &>(*this) & cargo;
	}
};

template<typename Handler>
void serializeState(Handler & h, Settings & settings, uint32_t & nextId, std::map<uint32_t, Caravan> & active)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS))
		h & settings & nextId & active;
	else if(!h.saving)
	{
		settings = {};
		settings.enabled = false;
		nextId = 1;
		active.clear();
	}
}

struct DwellingOrder
{
	ObjectInstanceID dwelling = ObjectInstanceID::NONE;
	int32_t row = -1;
	CreatureID creature = CreatureID::NONE;
	int32_t count = 0;

	template<typename Handler> void serialize(Handler & h)
	{
		h & dwelling & row & creature & count;
	}
};

struct TownOrder
{
	SlotID slot;
	CreatureID creature = CreatureID::NONE;
	int32_t count = 0;

	template<typename Handler> void serialize(Handler & h)
	{
		h & slot & creature & count;
	}
};

DLL_LINKAGE bool isFriendlyTown(const CGameState & gs, PlayerColor owner, const CGTownInstance * town);
DLL_LINKAGE bool isTownGarrisonAvailable(const CGTownInstance & town);
DLL_LINKAGE bool isExternalDwelling(const CGDwelling * dwelling);
Settings captureSettings(const IGameSettings & settings);
}
