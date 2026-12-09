/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/ResourceSet.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/mapObjects/GovernorProjectState.h"
#include "../../lib/Point.h"
#include "../render/EFont.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class CGObjectInstance;
class CIntObject;
class IImage;
namespace newHorizonsGovernors { struct ProjectQuote; }

namespace governorProjectUI
{
enum class ProjectCategory;

inline constexpr Point GOVERNOR_ICON_SIZE(44, 44);

struct InlineResourceRate
{
	GameResID resource = GameResID::NONE;
	std::string prefix;
	std::string suffix;
};

std::shared_ptr<IImage> loadPickerIcon(const char * prefix, std::string_view slug);
std::shared_ptr<IImage> loadCategoryIcon(ProjectCategory category);
std::shared_ptr<IImage> loadProjectIcon(newHorizonsGovernors::ProjectType type);
void appendRankBadge(std::vector<std::shared_ptr<CIntObject>> & elements, const Point & bottomRight, const std::string & rank);

std::optional<InlineResourceRate> shortResourceRate(newHorizonsGovernors::ProjectType type,
	const newHorizonsGovernors::ProjectQuote & quote, const CGObjectInstance * target);
void appendInlineResourceRate(std::vector<std::shared_ptr<CIntObject>> & elements,
	Point origin, EFonts font, int maxRightX, const InlineResourceRate & rate);
void appendCostStrip(std::vector<std::shared_ptr<CIntObject>> & elements,
	int leftX, int rightX, int centerY, const ResourceSet & cost, int days);
}
