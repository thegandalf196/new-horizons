/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../lib/mapObjects/GovernorProjectState.h"

#include <vector>

class CGameHandler;

namespace newHorizonsGovernors
{
struct ServiceSnapshot
{
	ObjectInstanceID town = ObjectInstanceID::NONE;
	ObjectInstanceID hero = ObjectInstanceID::NONE;
	PlayerColor owner = PlayerColor::NEUTRAL;
	int day = 0;
	int64_t work = 0;
	int64_t experience = 0;
	ProjectState project;
};

std::vector<ServiceSnapshot> snapshotGovernorDawn(CGameHandler & handler);
void settleGovernorDawn(CGameHandler & handler, const std::vector<ServiceSnapshot> & snapshots);
}
