/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <string>
class CArtifact;
class CGHeroInstance;
namespace supportEquipmentPresentation
{
std::string description(const CArtifact & artifact, const CGHeroInstance * hero);
}
