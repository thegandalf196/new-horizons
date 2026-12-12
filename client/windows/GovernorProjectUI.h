/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CWindowObject.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/mapObjects/GovernorProjectState.h"

#include <functional>

class CButton;
class CLabel;
class CTextBox;
class CGTownInstance;
class CGObjectInstance;
class CGMine;
namespace newHorizonsGovernors { struct ProjectQuote; }

namespace governorProjectUI
{
std::string appointmentDate(const CGTownInstance & town, uint32_t day);
std::string interregnumText(const CGTownInstance & town);
std::string romanStep(int level);
std::string workText(int64_t work);
std::string rateText(const CGTownInstance & town, newHorizonsGovernors::ProjectType type, SpellID spell);
std::string targetDescription(newHorizonsGovernors::ProjectType type, int level, int guardQuota = 0);
std::string projectRankBadge(newHorizonsGovernors::ProjectType type, int level);
std::string projectTitle(const newHorizonsGovernors::ProjectState & project);
std::string projectEffect(const CGTownInstance & town, const newHorizonsGovernors::ProjectState & project,
	const newHorizonsGovernors::ProjectQuote & quote);
std::string mineIncomeText(const CGMine & mine, int64_t quantity);
std::string projectedMineIncomeText(const CGMine & mine, const newHorizonsGovernors::ProjectQuote & quote);
void showDevelopmentCommissions(ObjectInstanceID town);
std::string projectFocusText(newHorizonsGovernors::ProjectFocus focus);
void chooseProjectFocus(ObjectInstanceID town, const newHorizonsGovernors::ProjectState & project,
	const std::vector<newHorizonsGovernors::ProjectFocus> & choices,
	std::function<void(const newHorizonsGovernors::ProjectState &)> confirm);
void confirmProject(ObjectInstanceID town, const newHorizonsGovernors::ProjectState & project);
std::string costText(const ResourceSet & cost);
std::string projectName(const newHorizonsGovernors::ProjectState & project);
std::string progressText(const CGTownInstance & town, const newHorizonsGovernors::ProjectState & project);
void showResearchCommissions(const CGTownInstance & town);
bool hasRecruitableDwellings(const CGTownInstance & town);
std::shared_ptr<CButton> createDwellingRecruitmentButton(ObjectInstanceID town);
void showDwellingRecruitment(ObjectInstanceID town);
std::string holdingDetails(const CGObjectInstance & object);
std::string mineGuardEffect(ObjectInstanceID mine, int quota, int quotedIncrease = -1);
}

class CGovernorProjectWindow final : public CWindowObject
{
	ObjectInstanceID townId;
	std::shared_ptr<CLabel> title;
	std::vector<std::shared_ptr<CIntObject>> panelWidgets;
	std::shared_ptr<CButton> assignment;
	std::shared_ptr<CButton> exit;
	std::shared_ptr<CButton> commission;
	std::shared_ptr<CButton> recruit;
	std::string lastStateKey;
	std::function<void()> appoint;
	void refresh(bool triggerRedraw);
public:
	CGovernorProjectWindow(ObjectInstanceID town, std::function<void()> appoint);
	void updateProject(ObjectInstanceID town);
	void show(Canvas & to) override;
	void showAll(Canvas & to) override;
};
