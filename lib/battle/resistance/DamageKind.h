/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <stdexcept>

VCMI_LIB_NAMESPACE_BEGIN

namespace battle
{
/// Which Resistance a damage instance answers to (resistance::kindFor in
/// DamageClassification.h). This header stays a leaf: it is included by
/// CStack.h and the battle packets, so it must not pull in the Resistance types.
/// What it is: Every producer of damage
/// names one; it is never inferred from an animation or a projectile.
enum class DamageKind : uint8_t
{
	/// Takes no Resistance: health costs, a share of damage that was already
	/// resolved (reflection), and physical harm that is neither a blow nor a
	/// shot (poison, moats).
	UNCLASSIFIED,
	/// Melee attacks and ordinary retaliations.
	MELEE,
	/// Shots, including a shooter's ability that strikes an adjacent unit.
	RANGED,
	/// Spells, damage cast or triggered by creatures, and magical effects of
	/// tides, Orders and artifacts.
	MAGIC
};

constexpr const char * damageKindName(DamageKind kind)
{
	switch(kind)
	{
	case DamageKind::MELEE: return "melee";
	case DamageKind::RANGED: return "ranged";
	case DamageKind::MAGIC: return "magic";
	default: return "unclassified";
	}
}

/// The kind as a packet carries it: written from the format that introduced
/// it, refused on read when it names no kind, and UNCLASSIFIED when read from
/// an older format. An older-format writer drops it; nothing there reads it.
template<typename Handler>
void serializeDamageKind(Handler & h, DamageKind & kind)
{
	if(h.hasFeature(Handler::Version::NEW_HORIZONS_RESISTANCE))
	{
		h & kind;
		if(kind > DamageKind::MAGIC)
			throw std::runtime_error("Invalid damage kind");
	}
	else if(!h.saving)
		kind = DamageKind::UNCLASSIFIED;
}
}

VCMI_LIB_NAMESPACE_END
