/*
 * NewHorizonsPerkBrowser.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "CWindowObject.h"

#include <memory>
#include <string>
#include <vector>

class CGHeroInstance;
class CButton;

/// Read-only catalogue of the saved perk definitions for one Skill, learned or
/// not; the hero's learned and lent perks are highlighted. Browsing changes nothing, except
/// that a perk which a worn item offers to lend can be chosen here.
class NewHorizonsPerkBrowser : public CWindowObject
{
	std::vector<std::shared_ptr<CIntObject>> elements;
	std::shared_ptr<CButton> closeButton;

public:
	NewHorizonsPerkBrowser(const CGHeroInstance & hero, const std::string & skillId);
};

/// Opens the browser for the hero's learned Skill at `skillIndex` when that Skill
/// has saved perks. Returns false otherwise, so the caller keeps its own info dialog.
bool openNewHorizonsPerkBrowser(const CGHeroInstance & hero, std::size_t skillIndex);
