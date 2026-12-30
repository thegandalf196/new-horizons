/*
 * HeroClassOddsWindow.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroClassOddsWindow.h"
#include "ChampionClassPresentation.h"
#include "CMessage.h"
#include "HeroClassLean.h"
#include "InfoWindows.h"
#include "NewHorizonsPerkBrowser.h"
#include "NewHorizonsPerkHelp.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/TextAlignment.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/entities/faction/CFaction.h"
#include "../../lib/entities/hero/ChampionClasses.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/entities/hero/NewHorizonsPrimaryGrowth.h"
#include "../../lib/entities/hero/PrimaryByLevel.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/MetaString.h"

namespace
{
constexpr int MARGIN = 18;
constexpr int COLUMNS = 5;
constexpr int SKILL_CELL_WIDTH = 132;
constexpr int CELL_GAP = 6;
constexpr int CELL_ICON = 32;
constexpr int CELL_TEXT_LEFT = CELL_ICON + 5;
constexpr int ROW_GAP = 6;
constexpr int TEXT_LINE = 16;
/// What the dialog frame adds around the window on each side.
constexpr int BORDER = 15;
constexpr int CONTENT_WIDTH = COLUMNS * SKILL_CELL_WIDTH + (COLUMNS - 1) * CELL_GAP;
constexpr int ODDS_WINDOW_WIDTH = 2 * MARGIN + CONTENT_WIDTH;

/// The class the hero has and its two champion classes.
constexpr int CLASS_SLOTS = 3;
constexpr int SLOT_GAP = 6;
constexpr int SLOT_WIDTH = (CONTENT_WIDTH - (CLASS_SLOTS - 1) * SLOT_GAP) / CLASS_SLOTS;
constexpr int SLOT_TOP = 8;
constexpr int SLOT_HEIGHT = 44;
constexpr int SLOT_ICON = static_cast<int>(championClassPresentation::IconSize::SMALL);

constexpr int ATTRIBUTE_WIDTH = CONTENT_WIDTH / GameConstants::PRIMARY_SKILLS;
constexpr int ATTRIBUTE_HEIGHT = 52;

const ColorRGBA NO_FILL(0, 0, 0, 0);
const ColorRGBA FRAME(123, 97, 57);
const ColorRGBA DIMMED(150, 140, 120);

struct SkillWeight
{
	SecondarySkill skill = SecondarySkill::NONE;
	std::string key;
	std::string name;
	int weight = 0;
};

std::string oddsText(const char * name, const std::string & classTextID = {})
{
	MetaString text;
	text.appendTextID(std::string("new-horizons.hero.classOdds.") + name);
	if(!classTextID.empty())
		text.replaceTokenTextID("%CLASS%", classTextID);
	return text.toString(&GAME->translator());
}

std::string skillName(const CGHeroInstance & hero, SecondarySkill skill, const std::string & fallback)
{
	try
	{
		return newHorizonsPerkHelp::skillLabel(&hero, skill);
	}
	catch(const std::exception &)
	{
		return fallback;
	}
}

int skillIconFrame(SecondarySkill skill)
{
	try
	{
		// A class-odds pane describes a prospective Basic offer.  The normal
		// CSkill icon family still carries the school/faction identity, while
		// the rank marker makes the preview distinct from a learned rank.
		return skill.toSkill()->getIconIndex(1);
	}
	catch(const std::exception &)
	{
		return -1;
	}
}

/// One odds-grid entry.  Left-click opens the Skill's read-only perk
/// catalogue exactly like a learned Skill in the hero window; Skills without
/// a saved catalogue keep the ordinary Skill information dialog.
class SkillOddsArea : public LRClickableAreaWTextComp
{
	const CGHeroInstance * hero;
	std::string skillId;

public:
	SkillOddsArea(const Rect & area, const CGHeroInstance & hero_, SecondarySkill skill)
		: LRClickableAreaWTextComp(area, ComponentType::SEC_SKILL), hero(&hero_)
	{
		component.subType = skill;
		component.value = 1;
		try
		{
			// Same identity as the hero window's learned-Skill click.
			skillId = skill.toSkill()->getJsonKey();
			text = newHorizonsPerkHelp::skillDescription(hero, skill, 1);
		}
		catch(const std::exception &)
		{
			component.type = ComponentType::NONE;
		}
	}

	void clickPressed(const Point & cursorPosition) override
	{
		if(!skillId.empty() && newHorizonsPerkHelp::skillDefinition(hero, skillId))
		{
			ENGINE->windows().createAndPushWindow<NewHorizonsPerkBrowser>(*hero, skillId);
			return;
		}
		if(!text.empty())
			LRClickableAreaWTextComp::clickPressed(cursorPosition);
	}
};

std::vector<SkillWeight> sortedSkillWeights(const CGHeroInstance & hero, const std::vector<newHorizonsHeroes::ClassSkillOdd> & odds)
{
	std::vector<SkillWeight> weights;
	for(const auto & entry : odds)
		weights.push_back({entry.skill, entry.key, skillName(hero, entry.skill, entry.key), entry.weight});
	std::stable_sort(weights.begin(), weights.end(), [](const SkillWeight & left, const SkillWeight & right)
	{
		return left.name < right.name;
	});
	return weights;
}

int nameHeight(const std::string & name)
{
	const auto lines = CMessage::breakText(name, SKILL_CELL_WIDTH - CELL_TEXT_LEFT, FONT_SMALL);
	return static_cast<int>(lines.size()) * TEXT_LINE;
}

void addSkillCell(std::vector<std::shared_ptr<CIntObject>> & elements, const CGHeroInstance & hero, const SkillWeight & entry, int total, const Rect & cell)
{
	// Icon, name and chance sit directly on the dialog surface, in the same
	// arrangement as the hero window's secondary-skill slots.
	if(const int frame = skillIconFrame(entry.skill); frame >= 0)
		elements.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("SECSKILL"), frame,
			Rect(cell.x, cell.y, CELL_ICON, CELL_ICON)));
	const int textLeft = cell.x + CELL_TEXT_LEFT;
	const int textWidth = SKILL_CELL_WIDTH - CELL_TEXT_LEFT;
	const int height = nameHeight(entry.name);
	elements.push_back(std::make_shared<CMultiLineLabel>(Rect(textLeft, cell.y, textWidth, height), FONT_SMALL,
		ETextAlignment::TOPLEFT, Colors::WHITE, entry.name));
	const std::string share = entry.weight > 0 ? (boost::format("%.1f%%") % (100.0 * entry.weight / total)).str() : "0%";
	elements.push_back(std::make_shared<CLabel>(textLeft, cell.y + height, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::YELLOW, share, textWidth));
	elements.push_back(std::make_shared<SkillOddsArea>(cell, hero, entry.skill));
}
}

HeroClassOdds HeroClassOdds::ofHero(const CGHeroInstance & hero)
{
	HeroClassOdds result;
	const auto * heroClass = hero.getHeroClass();
	result.classTextID = hero.getBaseClassNameTextID();
	if(const auto * faction = heroClass->faction.toFaction())
		result.factionTextID = faction->getNameTextID();
	result.attributeChances = newHorizonsHeroes::levelAttributeChances(hero);
	if(const auto growth = hero.getPrimaryGrowthView())
	{
		result.startingAttributes = growth->profile.starting;
		result.attributeIsDrawn = growth->profile.progressionVersion == newHorizonsHeroes::PRIMARY_PROFILE_VERSION_ROLLED_POINT;
	}
	else
	{
		for(size_t i = 0; i < result.startingAttributes.size() && i < heroClass->primarySkillInitial.size(); ++i)
			result.startingAttributes[i] = heroClass->primarySkillInitial[i];
	}
	result.skills = newHorizonsHeroes::classSkillOdds(hero);
	return result;
}

HeroClassOddsWindow::HeroClassOddsWindow(const CGHeroInstance & hero)
	: CWindowObject(BORDERED)
	, hero(hero)
{
	OBJECT_CONSTRUCTION;
	pos.w = ODDS_WINDOW_WIDTH;
	const auto background = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, ODDS_WINDOW_WIDTH, 1));
	elements.push_back(background);

	const auto odds = HeroClassOdds::ofHero(hero);
	// A small screen has no room for every text: a click on a slot shows those that are left out.
	for(const auto texts : {ChampionTexts::BOTH, ChampionTexts::CHOSEN, ChampionTexts::NONE})
	{
		elements.resize(1);
		pos.h = build(odds, texts);
		if(pos.h + 2 * BORDER <= ENGINE->screenDimensions().y)
			break;
	}
	background->pos.h = pos.h;
	updateShadow();
	center();
}

void HeroClassOddsWindow::addText(int y, const std::string & text)
{
	elements.push_back(std::make_shared<CLabel>(ODDS_WINDOW_WIDTH / 2, y, FONT_SMALL, ETextAlignment::TOPCENTER, Colors::WHITE, text, CONTENT_WIDTH));
}

int HeroClassOddsWindow::build(const HeroClassOdds & odds, ChampionTexts texts)
{
	addClassSlots(odds);
	int top = SLOT_TOP + SLOT_HEIGHT + 8;
	if(texts != ChampionTexts::NONE)
		top = addChampionTexts(top, texts == ChampionTexts::CHOSEN);
	const int footerTop = addSkills(odds, addAttributes(odds, top));
	elements.push_back(std::make_shared<CButton>(Point(ODDS_WINDOW_WIDTH / 2 - 32, footerTop + 4), AnimationPath::builtin("IOKAY"),
		CButton::tooltip(), [this]() { close(); }, EShortcut::GLOBAL_RETURN));
	return footerTop + 46;
}

void HeroClassOddsWindow::addClassSlots(const HeroClassOdds & odds)
{
	const auto * champions = hero.getChampionClassRules();
	const auto * chosen = hero.getChampionClass();
	const auto & translator = GAME->translator();
	for(int slot = 0; slot < CLASS_SLOTS; ++slot)
	{
		const Rect area(MARGIN + slot * (SLOT_WIDTH + SLOT_GAP), SLOT_TOP, SLOT_WIDTH, SLOT_HEIGHT);
		const auto * champion = slot > 0 && champions ? &champions->classes[slot - 1] : nullptr;
		const bool marked = chosen ? champion == chosen : slot == 0;
		elements.push_back(std::make_shared<TransparentFilledRectangle>(area, NO_FILL, marked ? Colors::YELLOW : FRAME));
		if(slot > 0 && !champion)
			continue;

		std::string title;
		std::string subtitle;
		int left = area.x;
		const bool dimmed = champion && chosen && !marked;
		if(champion)
		{
			title = championClassPresentation::name(*champion);
			subtitle = championClassPresentation::state(hero, *champion);
			elements.push_back(championClassPresentation::icon(*champion, area.topLeft() + Point(6, 6), championClassPresentation::IconSize::SMALL, dimmed));
			const auto help = championClassPresentation::help(*champion);
			elements.push_back(std::make_shared<LRClickableAreaWText>(area, title, help));
			left += SLOT_ICON + 6;
		}
		else
		{
			title = translator.translate(hero.getClassNameTextID());
			subtitle = translator.translate(chosen ? odds.classTextID : odds.factionTextID);
		}
		const int width = area.x + area.w - left;
		elements.push_back(std::make_shared<CLabel>(left + width / 2, SLOT_TOP + 14, FONT_MEDIUM, ETextAlignment::CENTER,
			dimmed ? DIMMED : Colors::YELLOW, title, width - 8));
		if(!subtitle.empty())
			elements.push_back(std::make_shared<CLabel>(left + width / 2, SLOT_TOP + 32, FONT_SMALL, ETextAlignment::CENTER,
				dimmed ? DIMMED : Colors::WHITE, subtitle, width - 8));
	}
}

int HeroClassOddsWindow::addChampionTexts(int top, bool chosenOnly)
{
	const auto * champions = hero.getChampionClassRules();
	if(!champions)
		return top;
	const auto * chosen = hero.getChampionClass();
	for(const auto & champion : champions->classes)
	{
		if(chosenOnly && chosen != &champion)
			continue;
		const auto text = championClassPresentation::name(champion) + ": " + championClassPresentation::description(champion);
		const int height = static_cast<int>(CMessage::breakText(text, CONTENT_WIDTH, FONT_SMALL).size()) * TEXT_LINE;
		elements.push_back(std::make_shared<CMultiLineLabel>(Rect(MARGIN, top, CONTENT_WIDTH, height), FONT_SMALL,
			ETextAlignment::TOPLEFT, chosen && chosen != &champion ? DIMMED : Colors::WHITE, text));
		top += height;
	}
	return top + 6;
}

int HeroClassOddsWindow::addAttributes(const HeroClassOdds & odds, int top)
{
	addText(top, oddsText(odds.attributeIsDrawn ? "attributes" : "attributesFixed", odds.classTextID));
	top += TEXT_LINE + 4;

	const int total = std::accumulate(odds.attributeChances.begin(), odds.attributeChances.end(), 0);
	for(int i = 0; i < GameConstants::PRIMARY_SKILLS; ++i)
	{
		const int left = MARGIN + i * ATTRIBUTE_WIDTH;
		const int textLeft = left + 56;
		const int textWidth = ATTRIBUTE_WIDTH - 58;
		const int chance = odds.attributeChances[i];
		const std::string value = !odds.attributeIsDrawn ? "+" + std::to_string(chance)
			: std::to_string(total > 0 ? (200 * chance + total) / (2 * total) : 0) + "%";
		MetaString start;
		start.appendTextID("new-horizons.hero.classOdds.start");
		start.replaceTokenNumber("%VALUE%", odds.startingAttributes[i]);

		elements.push_back(std::make_shared<TransparentFilledRectangle>(Rect(left, top, ATTRIBUTE_WIDTH, ATTRIBUTE_HEIGHT), NO_FILL, FRAME));
		// PSKIL42 keeps Knowledge in frame 5; frame 3 is the spell-point orb.
		elements.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), i == PrimarySkill::KNOWLEDGE ? 5 : i, 0, left + 6, top + 5));
		elements.push_back(std::make_shared<CLabel>(textLeft, top + 3, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW,
			GAME->translator().translate("new-horizons.hero.classOdds.attribute", i), textWidth));
		elements.push_back(std::make_shared<CLabel>(textLeft, top + 17, FONT_MEDIUM, ETextAlignment::TOPLEFT, Colors::WHITE, value, textWidth));
		elements.push_back(std::make_shared<CLabel>(textLeft, top + 34, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE,
			start.toString(&GAME->translator()), textWidth));
	}
	top += ATTRIBUTE_HEIGHT + 4;

	const auto lean = heroClassLean::fromGrowth(odds.attributeChances);
	MetaString leanText;
	leanText.appendTextID("new-horizons.hero.classOdds.lean");
	leanText.replaceTokenNumber("%MIGHT%", lean.mightPercent);
	leanText.replaceTokenNumber("%MAGIC%", lean.magicPercent);
	addText(top, leanText.toString(&GAME->translator()));
	top += TEXT_LINE;

	if(odds.attributeIsDrawn)
	{
		addText(top, oddsText("fixedDraw"));
		top += TEXT_LINE;
	}
	if(const auto * steps = newHorizonsHeroes::primaryByLevel(hero))
	{
		MetaString specialty;
		specialty.appendTextID("new-horizons.hero.classOdds.specialty");
		specialty.replaceTokenTextID("%HERO%", hero.getNameTextID());
		specialty.replaceTokenRawString("%GAIN%", steps->gainText());
		specialty.replaceTokenNumber("%LEVELS%", steps->levelStep);
		addText(top, specialty.toString(&GAME->translator()));
		top += TEXT_LINE;
	}
	return top + 6;
}

int HeroClassOddsWindow::addSkills(const HeroClassOdds & odds, int top)
{
	const auto weights = sortedSkillWeights(hero, odds.skills);
	if(weights.empty())
	{
		addText(top, oddsText("noSkills"));
		return top + TEXT_LINE;
	}
	const auto text = oddsText("skills", odds.classTextID);
	const int textHeight = static_cast<int>(CMessage::breakText(text, CONTENT_WIDTH, FONT_SMALL).size()) * TEXT_LINE;
	elements.push_back(std::make_shared<CMultiLineLabel>(Rect(MARGIN, top, CONTENT_WIDTH, textHeight), FONT_SMALL,
		ETextAlignment::TOPCENTER, Colors::WHITE, text));
	top += textHeight + 6;

	const int total = newHorizonsHeroes::totalWeight(odds.skills);
	for(size_t first = 0; first < weights.size(); first += COLUMNS)
	{
		// A row grows when one of its names needs a second line.
		const size_t end = std::min(first + COLUMNS, weights.size());
		int height = 0;
		for(size_t i = first; i < end; ++i)
			height = std::max(height, nameHeight(weights[i].name) + TEXT_LINE);
		for(size_t i = first; i < end; ++i)
			addSkillCell(elements, hero, weights[i], total,
				Rect(MARGIN + static_cast<int>(i - first) * (SKILL_CELL_WIDTH + CELL_GAP), top, SKILL_CELL_WIDTH, height));
		top += height + ROW_GAP;
	}
	return top;
}

HeroClassNameArea::HeroClassNameArea()
{
	addUsedEvents(LCLICK | SHOW_POPUP);
}

void HeroClassNameArea::setHero(const CGHeroInstance & newHero, CLabel & classLine)
{
	hero = &newHero;
	hoverText = oddsText("hover", newHero.getClassNameTextID());
	// A centred label's position is its text centre (its box has no size).
	const auto font = ENGINE->renderHandler().loadFont(classLine.font);
	pos.w = static_cast<int>(font->getStringWidth(classLine.getText()));
	pos.h = static_cast<int>(font->getLineHeight());
	moveTo(classLine.pos.center() - Point(pos.w / 2, pos.h / 2));
}

void HeroClassNameArea::clickPressed(const Point & cursorPosition)
{
	if(hero)
		ENGINE->windows().createAndPushWindow<HeroClassOddsWindow>(*hero);
}

void HeroClassNameArea::showPopupWindow(const Point & cursorPosition)
{
	if(hero)
		ENGINE->windows().createAndPushWindow<CRClickPopupInt>(std::make_shared<HeroClassOddsWindow>(*hero));
}
