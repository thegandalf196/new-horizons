/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectWidgets.h"
#include "GovernorProjectPicker.h"

#include "../GameEngine.h"
#include "../render/Colors.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "render/IImage.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/MiscObjects.h"

#include <algorithm>
#include <array>

namespace governorProjectUI
{
namespace
{
struct CategoryIconInfo
{
	ProjectCategory category;
	const char * icon;
	SecondarySkill::Type fallbackSkill;
};

constexpr std::array categoryIcons = {
	CategoryIconInfo{ProjectCategory::TERRAIN, "terrain", SecondarySkill::PATHFINDING},
	CategoryIconInfo{ProjectCategory::ECONOMIC, "economic", SecondarySkill::ESTATES},
	CategoryIconInfo{ProjectCategory::MILITARY, "military", SecondarySkill::ARMORER},
	CategoryIconInfo{ProjectCategory::MAGIC, "magic", SecondarySkill::SORCERY},
	CategoryIconInfo{ProjectCategory::LOGISTICS, "logistics", SecondarySkill::LOGISTICS},
	CategoryIconInfo{ProjectCategory::FACTION, "faction", SecondarySkill::LEADERSHIP},
};

std::optional<std::pair<GameResID, int64_t>> singleNonZeroResource(const ResourceSet & resources)
{
	std::optional<std::pair<GameResID, int64_t>> found;
	for(ResourceSet::nziterator it(resources); it.valid(); it++)
	{
		if(found)
			return std::nullopt;
		found = {it->resType, it->resVal};
	}
	return found;
}
}

std::shared_ptr<IImage> loadPickerIcon(const char * prefix, std::string_view slug)
{
	const auto path = ImagePath::builtin("GovernorProjectIcons/" + std::string(prefix) + std::string(slug) + ".png");
	if(!CResourceHandler::get()->existsResource(path.addPrefix("DATA/")))
		return {};

	auto image = ENGINE->renderHandler().loadImage(path, EImageBlitMode::COLORKEY);
	if(image && image->dimensions() != GOVERNOR_ICON_SIZE)
		image->scaleTo(GOVERNOR_ICON_SIZE, EScalingAlgorithm::NEAREST);
	return image;
}

std::shared_ptr<IImage> loadCategoryIcon(ProjectCategory category)
{
	const auto & info = categoryIcons[static_cast<size_t>(category)];
	if(auto icon = loadPickerIcon("category-", info.icon))
		return icon;
	return ENGINE->renderHandler().loadImage(AnimationPath::builtin("SECSKILL"),
		3 + info.fallbackSkill * 3, 0, EImageBlitMode::COLORKEY);
}

std::shared_ptr<IImage> loadProjectIcon(newHorizonsGovernors::ProjectType type)
{
	const auto listings = projectListings();
	const auto listing = std::ranges::find(listings, type, &ProjectListing::type);
	if(listing != listings.end())
	{
		if(auto icon = loadPickerIcon("project-", listing->icon))
			return icon;
		return loadCategoryIcon(listing->category);
	}
	return loadCategoryIcon(ProjectCategory::ECONOMIC);
}

void appendRankBadge(std::vector<std::shared_ptr<CIntObject>> & elements, const Point & bottomRight, const std::string & rank)
{
	if(rank.empty())
		return;
	const auto font = ENGINE->renderHandler().loadFont(FONT_TINY);
	const int width = static_cast<int>(font->getStringWidth(rank)) + 4;
	const int height = static_cast<int>(font->getLineHeight()) + 2;
	elements.push_back(std::make_shared<TransparentFilledRectangle>(
		Rect(bottomRight.x - width, bottomRight.y - height, width, height), ColorRGBA(27, 15, 7, 235)));
	elements.push_back(std::make_shared<CLabel>(bottomRight.x - 2, bottomRight.y - 1,
		FONT_TINY, ETextAlignment::BOTTOMRIGHT, Colors::YELLOW, rank));
}

std::optional<InlineResourceRate> shortResourceRate(newHorizonsGovernors::ProjectType type,
	const newHorizonsGovernors::ProjectQuote & quote, const CGObjectInstance * target)
{
	using newHorizonsGovernors::ProjectType;
	switch(type)
	{
		case ProjectType::MINE:
			if(const auto * mine = dynamic_cast<const CGMine *>(target))
			{
				const auto income = newHorizonsGovernors::mineIncomeWithAdditionalOutput(*mine,
					quote.dailyIncomeIncrease[mine->producedResource]);
				return InlineResourceRate{mine->producedResource,
					"Output " + std::to_string(income[mine->producedResource]), " per day"};
			}
			return std::nullopt;
		case ProjectType::PASTURES:
		case ProjectType::TAX_REFORM:
			if(const auto single = singleNonZeroResource(quote.dailyIncomeIncrease))
				return InlineResourceRate{single->first, "+" + std::to_string(single->second), " per day"};
			return std::nullopt;
		case ProjectType::FISHERY:
		{
			const auto * town = dynamic_cast<const CGTownInstance *>(target);
			if(town && newHorizonsGovernors::projectExpansionEnabled(*town->cb))
				return std::nullopt;
			if(const auto single = singleNonZeroResource(quote.dailyIncomeIncrease))
				return InlineResourceRate{single->first, "+" + std::to_string(single->second), " per day"};
			return std::nullopt;
		}
		case ProjectType::STONE_QUARRY:
			if(quote.constructionOreDiscountIncrease > 0)
				return InlineResourceRate{GameResID::ORE,
					"-" + std::to_string(quote.constructionOreDiscountIncrease), " per building"};
			return std::nullopt;
		case ProjectType::FORESTRY:
			if(quote.constructionWoodDiscountIncrease > 0)
				return InlineResourceRate{GameResID::WOOD,
					"-" + std::to_string(quote.constructionWoodDiscountIncrease), " per building"};
			return std::nullopt;
		default:
			return std::nullopt;
	}
}

void appendInlineResourceRate(std::vector<std::shared_ptr<CIntObject>> & elements,
	Point origin, EFonts font, int maxRightX, const InlineResourceRate & rate)
{
	const auto fontPtr = ENGINE->renderHandler().loadFont(font);
	int x = origin.x;
	if(!rate.prefix.empty())
	{
		elements.push_back(std::make_shared<CLabel>(x, origin.y, font, ETextAlignment::CENTERLEFT,
			Colors::WHITE, rate.prefix, std::max(1, maxRightX - x)));
		x += static_cast<int>(fontPtr->getStringWidth(rate.prefix)) + 3;
	}
	auto icon = std::make_shared<CAnimImage>(AnimationPath::builtin("SMALRES"), rate.resource, 0, x, origin.y);
	icon->moveBy(Point(0, -(icon->pos.h / 2)));
	x += icon->pos.w + 2;
	elements.push_back(std::move(icon));
	if(!rate.suffix.empty() && x < maxRightX)
		elements.push_back(std::make_shared<CLabel>(x, origin.y, font, ETextAlignment::CENTERLEFT,
			Colors::WHITE, rate.suffix, std::max(1, maxRightX - x)));
}

void appendCostStrip(std::vector<std::shared_ptr<CIntObject>> & elements,
	int leftX, int rightX, int centerY, const ResourceSet & cost, int days)
{
	const auto fontPtr = ENGINE->renderHandler().loadFont(FONT_TINY);
	const std::string daysLabel = days > 0
		? std::to_string(days) + (days == 1 ? " day" : " days") : "";
	int costLimitX = rightX;
	if(!daysLabel.empty())
	{
		const int daysW = static_cast<int>(fontPtr->getStringWidth(daysLabel));
		elements.push_back(std::make_shared<CLabel>(rightX, centerY, FONT_TINY,
			ETextAlignment::CENTERRIGHT, Colors::WHITE, daysLabel));
		costLimitX = rightX - daysW - 6;
	}

	int x = leftX;
	constexpr int smallResWidth = 20;
	for(ResourceSet::nziterator it(cost); it.valid(); it++)
	{
		const std::string amount = std::to_string(it->resVal);
		const int amountW = static_cast<int>(fontPtr->getStringWidth(amount));
		if(x + smallResWidth + 2 + amountW > costLimitX && x > leftX)
			break;
		auto icon = std::make_shared<CAnimImage>(AnimationPath::builtin("SMALRES"), it->resType, 0, x, centerY);
		icon->moveBy(Point(0, -(icon->pos.h / 2)));
		x += icon->pos.w + 2;
		elements.push_back(std::move(icon));
		elements.push_back(std::make_shared<CLabel>(x, centerY, FONT_TINY,
			ETextAlignment::CENTERLEFT, Colors::WHITE, amount));
		x += amountW + 6;
	}
	if(x == leftX && costLimitX > leftX)
		elements.push_back(std::make_shared<CLabel>(leftX, centerY, FONT_TINY,
			ETextAlignment::CENTERLEFT, Colors::WHITE, "Free", costLimitX - leftX));
}
}
