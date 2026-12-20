/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/mapObjects/SkeletonTransformer.h"

#include <string>

class CArmedInstance;
class IGameInfoCallback;
class IMarket;

/// Skeleton Transformer preview of a Necropolis governor's Ossuary Rites allowance.
namespace ossuaryRitesPreview
{
/// Remaining lossless hit points this week for the army's owner at this market, or zero.
int64_t allowance(const IGameInfoCallback & callback, const IMarket * market, const CArmedInstance & army);
/// The preview's extra help line, empty when no hit points convert at full value.
std::string note(const newHorizonsSkeletonTransformer::Plan & preview);
}
