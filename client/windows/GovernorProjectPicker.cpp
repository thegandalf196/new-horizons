/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectPicker.h"

#include "CWindowObject.h"
#include "../GameEngine.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "render/IImage.h"
#include "../widgets/Buttons.h"
#include "../widgets/ControllerActionButton.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/ObjectLists.h"
#include "../widgets/Slider.h"
#include "../widgets/TextControls.h"
#include "../../lib/filesystem/Filesystem.h"

#include <algorithm>
#include <array>
#include <map>
#include <utility>

namespace governorProjectUI
{
namespace
{
constexpr Point ICON_SIZE(44, 44); // Native medium secondary skill (SECSKILL).
constexpr Point CONTENT_ORIGIN(15, 145);
constexpr Point CATEGORY_SIZE(132, 64);
constexpr Point PROJECT_SIZE(247, 53);
constexpr int CATEGORY_COLUMNS = 2;
constexpr int PROJECT_ROW_STEP = 57;
constexpr int VISIBLE_PROJECTS = 4;

struct CategoryPresentation
{
	ProjectCategory category;
	const char * name;
	const char * icon;
	SecondarySkill::Type fallbackSkill;
	const char * empty;
};

constexpr std::array categories = {
	CategoryPresentation{ProjectCategory::TERRAIN, "Terrain", "terrain", SecondarySkill::PATHFINDING,
		"No terrain commissions are available. Claims and eligible terrain determine which projects can be started here."},
	CategoryPresentation{ProjectCategory::ECONOMIC, "Economic", "economic", SecondarySkill::ESTATES,
		"No mines can be developed here. Check for owned mines in this district with development still available."},
	CategoryPresentation{ProjectCategory::MILITARY, "Military", "military", SecondarySkill::ARMORER,
		"No military commissions are available. Check the town's fortifications and the owned mines and dwellings in its district."},
	CategoryPresentation{ProjectCategory::MAGIC, "Magic", "magic", SecondarySkill::SORCERY,
		"No research commissions are available. A Mage Guild is required, and each research offer has its own requirements."},
	CategoryPresentation{ProjectCategory::LOGISTICS, "Logistics", "logistics", SecondarySkill::LOGISTICS,
		"No further jurisdiction expansion is available for this town."},
	CategoryPresentation{ProjectCategory::FACTION, "Faction", "faction", SecondarySkill::LEADERSHIP,
		"No faction commissions are available. Eligible faction buildings unlock their own projects."},
};

struct PickerCardContent
{
	std::string title;
	std::string detail;
	std::string rank;
	std::string effect;
	std::optional<InlineResourceRate> resourceRate;
	ResourceSet cost;
	int days = 0;
	bool projectRow = false;
	std::shared_ptr<IImage> icon;
};

class GovernorPickerCard final : public CIntObject
{
	std::vector<std::shared_ptr<CIntObject>> elements;
	std::shared_ptr<GraphicalPrimitiveCanvas> selection;
	std::function<void()> select, accept, showHelp;

public:
	GovernorPickerCard(Point size, const PickerCardContent & content, bool selected,
		std::function<void()> select, std::function<void()> accept, std::function<void()> help)
		: CIntObject(LCLICK | DOUBLECLICK | (help ? SHOW_POPUP : 0)),
		select(std::move(select)), accept(std::move(accept)), showHelp(std::move(help))
	{
		OBJECT_CONSTRUCTION;
		pos.w = size.x;
		pos.h = size.y;
		setRedrawParent(true);

		elements.push_back(std::make_shared<TransparentFilledRectangle>(Rect(Point(), size),
			ColorRGBA(30, 15, 6, 75), ColorRGBA(145, 111, 71)));
		const Point art(6, (size.y - ICON_SIZE.y) / 2);
		if(content.icon)
			elements.push_back(std::make_shared<CPicture>(content.icon, art));
		if(!content.rank.empty())
			appendRankBadge(elements, art + ICON_SIZE - Point(1, 1), content.rank);

		const int textX = art.x + ICON_SIZE.x + 7;
		const int rightX = size.x - 7;
		const int labelWidth = rightX - textX;
		if(!content.projectRow)
		{
			elements.push_back(std::make_shared<CLabel>(textX, size.y / 2, FONT_SMALL,
				ETextAlignment::CENTERLEFT, Colors::YELLOW, content.title, labelWidth));
		}
		else
		{
			int titleMaxWidth = labelWidth;
			if(!content.detail.empty())
			{
				const auto tinyFont = ENGINE->renderHandler().loadFont(FONT_TINY);
				const int detailW = std::min(labelWidth / 2, static_cast<int>(tinyFont->getStringWidth(content.detail)));
				elements.push_back(std::make_shared<CLabel>(rightX, 11, FONT_TINY,
					ETextAlignment::CENTERRIGHT, Colors::WHITE, content.detail, detailW));
				titleMaxWidth = std::max(1, labelWidth - detailW - 5);
			}
			elements.push_back(std::make_shared<CLabel>(textX, 11, FONT_SMALL,
				ETextAlignment::CENTERLEFT, Colors::YELLOW, content.title, titleMaxWidth));
			if(content.resourceRate)
				appendInlineResourceRate(elements, Point(textX, 28), FONT_SMALL, rightX, *content.resourceRate);
			else if(!content.effect.empty())
				elements.push_back(std::make_shared<CLabel>(textX, 28, FONT_SMALL,
					ETextAlignment::CENTERLEFT, Colors::WHITE, content.effect, labelWidth));
			appendCostStrip(elements, textX, rightX, 44, content.cost, content.days);
		}

		selection = std::make_shared<GraphicalPrimitiveCanvas>(Rect(Point(), size));
		selection->addRectangle(Point(), size, Colors::YELLOW);
		selection->setEnabled(selected);
	}

	void setSelected(bool selected)
	{
		selection->setEnabled(selected);
		redraw();
	}

	void clickPressed(const Point &) override { select(); }
	void clickDouble(const Point &) override { accept(); }
	void showPopupWindow(const Point &) override
	{
		if(showHelp)
			showHelp();
	}
};

class GovernorProjectPicker final : public CWindowObject
{
	std::vector<PickerCardContent> contents;
	std::vector<std::shared_ptr<GovernorPickerCard>> grid;
	std::shared_ptr<CListBox> list;
	std::vector<std::shared_ptr<CIntObject>> controls;
	std::function<void(size_t)> onSelect, onHelp;
	std::function<void()> onBack;
	int selected = 0;

	std::shared_ptr<GovernorPickerCard> makeCard(size_t index, Point size)
	{
		std::function<void()> help;
		if(onHelp)
			help = [this, index] { onHelp(index); };
		return std::make_shared<GovernorPickerCard>(size, contents[index], static_cast<int>(index) == selected,
			[this, index] { selectIndex(static_cast<int>(index)); },
			[this, index] { selectIndex(static_cast<int>(index)); acceptSelection(); }, std::move(help));
	}

	std::shared_ptr<GovernorPickerCard> cardAt(int index)
	{
		if(list)
			return std::static_pointer_cast<GovernorPickerCard>(list->getItem(index));
		return grid[index];
	}

	void selectIndex(int index)
	{
		if(index == selected)
			return;
		const int previous = std::exchange(selected, index);
		if(const auto prior = cardAt(previous))
			prior->setSelected(false);
		if(list)
			list->scrollTo(index);
		if(const auto current = cardAt(index))
			current->setSelected(true);
	}

	void acceptSelection()
	{
		if(contents.empty())
			return;
		const auto callback = onSelect;
		const auto index = selected;
		close();
		callback(index);
	}

	void cancel()
	{
		const auto callback = onBack;
		close();
		if(callback)
			callback();
	}

	void makeGrid()
	{
		for(size_t i = 0; i < contents.size(); ++i)
		{
			auto card = makeCard(i, CATEGORY_SIZE);
			card->moveBy(CONTENT_ORIGIN + Point(static_cast<int>(i % CATEGORY_COLUMNS) * 139,
				static_cast<int>(i / CATEGORY_COLUMNS) * 74));
			grid.push_back(std::move(card));
		}
	}

	void makeList()
	{
		const int scrollBar = contents.size() > VISIBLE_PROJECTS ? 1 : 0;
		list = std::make_shared<CListBox>([this](size_t index) -> std::shared_ptr<CIntObject> {
			return index < contents.size() ? makeCard(index, PROJECT_SIZE) : nullptr;
		}, CONTENT_ORIGIN, Point(0, PROJECT_ROW_STEP), VISIBLE_PROJECTS, contents.size(),
			0, scrollBar, Rect(253, 0, PROJECT_ROW_STEP * VISIBLE_PROJECTS - 4, 0));
		list->setRedrawParent(true);
		if(const auto slider = list->getSlider())
		{
			slider->removeUsedEvents(KEYBOARD);
			slider->setInertiaEnabled(true);
			slider->setScrollBounds(Rect(-253, 0, 269, PROJECT_ROW_STEP * VISIBLE_PROJECTS));
		}
		list->onScroll = [this] {
			const int first = static_cast<int>(list->getPos());
			selectIndex(std::clamp(selected, first, first + VISIBLE_PROJECTS - 1));
		};
	}

public:
	GovernorProjectPicker(std::string title, bool categories, const char * empty,
		std::vector<PickerCardContent> contents, std::function<void(size_t)> select,
		std::function<void(size_t)> help, std::function<void()> back)
		: CWindowObject(PLAYER_COLORED, ImagePath::builtin("TPGATE")), contents(std::move(contents)),
		onSelect(std::move(select)), onHelp(std::move(help)), onBack(std::move(back))
	{
		OBJECT_CONSTRUCTION;
		addUsedEvents(KEYBOARD);

		// TPGATE bakes in narrow list rules and a scrollbar gutter. Replace only that inset.
		const Rect inset(12, 112, 280, 267);
		controls.push_back(std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), inset));
		controls.push_back(std::make_shared<TransparentFilledRectangle>(inset,
			ColorRGBA(20, 11, 5, 52), ColorRGBA(101, 72, 45)));

		controls.push_back(std::make_shared<CLabel>(152, 51, FONT_BIG, ETextAlignment::CENTER,
			Colors::YELLOW, title, 266));
		if(this->contents.empty())
			controls.push_back(std::make_shared<CMultiLineLabel>(Rect(26, 161, 252, 146), FONT_SMALL,
				ETextAlignment::CENTER, Colors::WHITE, empty));
		else
		{
			controls.push_back(std::make_shared<CLabel>(152, 129, FONT_SMALL, ETextAlignment::CENTER,
				Colors::WHITE, categories ? "Choose a field of work." : "Right-click for full details."));
			if(categories)
				makeGrid();
			else
				makeList();
		}
		// TPGATE has a fixed slot for the accept button; an empty list shows it blocked rather than a bare slot.
		auto accept = std::make_shared<CControllerActionButton>(Point(15, 402),
			AnimationPath::builtin("IOKAY.DEF"), CButton::tooltip(), [this] { acceptSelection(); }, EShortcut::GLOBAL_ACCEPT);
		accept->block(this->contents.empty());
		controls.push_back(accept);
		controls.push_back(std::make_shared<CControllerActionButton>(Point(228, 402),
			AnimationPath::builtin("ICANCEL.DEF"), CButton::tooltip(), [this] { cancel(); }, EShortcut::GLOBAL_CANCEL));
	}

	void keyPressed(EShortcut key) override
	{
		if(contents.empty())
			return;
		int next = selected;
		const bool isGrid = !grid.empty();
		const int verticalStep = isGrid ? CATEGORY_COLUMNS : 1;
		const int last = static_cast<int>(contents.size()) - 1;
		switch(key)
		{
			case EShortcut::MOVE_LEFT: if(isGrid) next -= selected % CATEGORY_COLUMNS; break;
			case EShortcut::MOVE_RIGHT: if(isGrid) next += CATEGORY_COLUMNS - 1 - selected % CATEGORY_COLUMNS; break;
			case EShortcut::MOVE_UP: if(selected >= verticalStep) next -= verticalStep; break;
			case EShortcut::MOVE_DOWN: if(selected + verticalStep <= last) next += verticalStep; break;
			case EShortcut::MOVE_PAGE_UP: next -= VISIBLE_PROJECTS; break;
			case EShortcut::MOVE_PAGE_DOWN: next += VISIBLE_PROJECTS; break;
			case EShortcut::MOVE_FIRST: next = 0; break;
			case EShortcut::MOVE_LAST: next = last; break;
			default: return;
		}
		selectIndex(std::clamp(next, 0, last));
	}
};
}

void showProjectCategories(std::function<void(ProjectCategory)> select)
{
	std::vector<PickerCardContent> entries;
	for(const auto & category : categories)
		entries.push_back({category.name, {}, {}, {}, std::nullopt, {}, 0, false, loadCategoryIcon(category.category)});
	auto callback = [select = std::move(select)](size_t index) { select(categories[index].category); };
	ENGINE->windows().createAndPushWindow<GovernorProjectPicker>("Governor Projects", true, "",
		std::move(entries), std::move(callback), nullptr, nullptr);
}

void showProjectPicker(ProjectCategory category, std::vector<ProjectPickerEntry> entries,
	std::function<void(size_t)> select, std::function<void(size_t)> help, std::function<void()> back)
{
	const auto & group = categories[static_cast<size_t>(category)];
	std::map<newHorizonsGovernors::ProjectType, std::shared_ptr<IImage>> icons;
	std::vector<PickerCardContent> contents;
	for(auto & entry : entries)
	{
		auto [icon, inserted] = icons.try_emplace(entry.type);
		if(inserted)
			icon->second = loadProjectIcon(entry.type);
		contents.push_back({std::move(entry.title), std::move(entry.detail), std::move(entry.rank),
			std::move(entry.effect), std::move(entry.resourceRate), entry.cost, entry.days, true, icon->second});
	}
	ENGINE->windows().createAndPushWindow<GovernorProjectPicker>(std::string(group.name) + " Projects",
		false, group.empty, std::move(contents), std::move(select), std::move(help), std::move(back));
}
}
