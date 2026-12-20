/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CGameHandler;
class CGTownInstance;

namespace newHorizonsGovernors
{
struct ProjectState;
void completeFactionProject(CGameHandler & handler, const CGTownInstance & town, const ProjectState & project);
}
