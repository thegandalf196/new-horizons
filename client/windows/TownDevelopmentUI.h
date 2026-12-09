/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <memory>
#include <string>

class CGHeroInstance;
class CGTownInstance;
class CIntObject;
class Rect;

namespace townDevelopmentUI
{
void inspectSpecialization(const CGTownInstance & town);
void openRenameDialog(const CGTownInstance & town);
void showSpecializationPopup(const CGTownInstance & town, const Rect & anchor);
std::shared_ptr<CIntObject> createTitle(const CGTownInstance & town, const Rect & area);
std::string governorExperienceText(const CGTownInstance & town, const CGHeroInstance & hero);
}
