/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <memory>
#include <string>

class CGTownInstance;
class CIntObject;
class Rect;

namespace townEstateUI
{
void showAdministration(const CGTownInstance & town);
std::shared_ptr<CIntObject> createGovernorAccess(const CGTownInstance & town, const Rect & area);
std::string incomeHelp(const CGTownInstance & town);
std::string capitolHelp(const CGTownInstance & town, bool blocked);
std::string constructionHelp(const CGTownInstance & town);
}
