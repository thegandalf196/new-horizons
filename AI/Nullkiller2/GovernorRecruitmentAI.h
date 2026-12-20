/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <vector>
class CGDwelling;
class CGTownInstance;
namespace NK2AI
{
class AIGateway;
/// Owned developed sources in stable order, sharing their ordinary external stock.
std::vector<const CGDwelling *> governedRecruitmentDwellings(const AIGateway & gateway, const CGTownInstance & town);
}
