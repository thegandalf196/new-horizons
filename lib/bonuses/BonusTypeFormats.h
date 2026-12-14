/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BonusEnum.h"
#include "../serializer/ESerializationVersion.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace bonusTypeFormats
{
/// First save and wire format that may carry a bonus of this type. A writer
/// of an older format refuses the bonus instead of producing a stream whose
/// reader would take the number for another type. NONE: every supported
/// format knows the type. A bonus type added after the oldest supported
/// format gets its line here and nowhere else.
constexpr ESerializationVersion first(BonusType type)
{
	switch(type)
	{
	case BonusType::GENERAL_DAMAGE_PREMY_PERMILLE:
		return ESerializationVersion::NEW_HORIZONS_STRONGHOLD_SPECIALTIES;
	case BonusType::RESISTANCE:
	case BonusType::RESISTANCE_PENETRATION:
		return ESerializationVersion::NEW_HORIZONS_RESISTANCE;
	case BonusType::MAGIC_SHOT:
	case BonusType::SPELL_GROUNDING:
		return ESerializationVersion::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING;
	default:
		return ESerializationVersion::NONE;
	}
}
}

VCMI_LIB_NAMESPACE_END
