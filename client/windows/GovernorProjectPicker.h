/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "GovernorProjectWidgets.h"
#include "../../lib/ResourceSet.h"
#include "../../lib/mapObjects/GovernorProjectState.h"

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace governorProjectUI
{
enum class ProjectCategory { TERRAIN, ECONOMIC, MILITARY, MAGIC, LOGISTICS, FACTION };
enum class ProjectTarget { TOWN, HOLDING, SPELL };

struct ProjectListing
{
	newHorizonsGovernors::ProjectType type;
	ProjectCategory category;
	ProjectTarget target;
	std::string_view icon;
};

struct ProjectPickerEntry
{
	newHorizonsGovernors::ProjectType type;
	std::string title;
	std::string detail;
	std::string rank;
	std::string effect;
	std::optional<InlineResourceRate> resourceRate;
	ResourceSet cost;
	int days = 0;
};

std::span<const ProjectListing> projectListings();
void showProjectCategories(std::function<void(ProjectCategory)> select);
void showProjectPicker(ProjectCategory category, std::vector<ProjectPickerEntry> entries,
	std::function<void(size_t)> select, std::function<void(size_t)> help, std::function<void()> back);
}
