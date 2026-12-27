/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../constants/EntityIdentifiers.h"

class CArtifact;

/// The text of an artifact in a popup. Every popup about an artifact takes its text from here.
namespace artifactPopupText
{
/// Names of the places that the item fills when a hero, commander or creature wears it.
DLL_LINKAGE std::string slotNames(const CArtifact & artifact);
/// Name and slot above the text. A title that the text brings along is left out.
DLL_LINKAGE std::string withHeader(const CArtifact & artifact, const std::string & text);
/// Name, slot and description. The spell is the one of a scroll; without it, the scroll keeps its secret.
DLL_LINKAGE std::string describe(const CArtifact & artifact, SpellID scrollSpell = SpellID::NONE);
}
