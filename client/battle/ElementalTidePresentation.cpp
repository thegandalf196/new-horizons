/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ElementalTidePresentation.h"
#include "../GameEngine.h"
#include "../../lib/Point.h"
#include "render/IImage.h"
#include "render/IRenderHandler.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/battle/resistance/ResistanceBonusBridge.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace elementalTidePresentation
{
namespace
{
namespace tides = newHorizonsElementalTides;

struct TidePresentationConfig
{
	std::array<Style, 4> styles;
	int orbSize = 64;
	int badgeSize = 16;
	TideOrbTimeline::Layout swirl;
};

uint32_t tideMilliseconds(const JsonNode & node, uint32_t fallback)
{
	return node.isNumber() && node.Integer() > 0 ? static_cast<uint32_t>(node.Integer()) : fallback;
}

TideOrbTimeline::Layout tideSwirlLayout(const JsonNode & node)
{
	TideOrbTimeline::Layout layout;
	layout.idleFrames = std::max(1, static_cast<int>(node["idleFrames"].Integer()));
	layout.enterFrames = std::max(1, static_cast<int>(node["enterFrames"].Integer()));
	layout.frameMs = tideMilliseconds(node["frameMs"], layout.frameMs);
	layout.delayMs = tideMilliseconds(node["delayMs"], layout.delayMs);
	layout.enterMs = tideMilliseconds(node["enterMs"], layout.enterMs);
	layout.leaveMs = tideMilliseconds(node["leaveMs"], layout.leaveMs);
	return layout;
}

const TidePresentationConfig & tidePresentationConfig()
{
	static const TidePresentationConfig config = []
	{
		TidePresentationConfig result;
		const JsonNode node(JsonPath::builtin("config/widgets/elementalTides.json"));
		result.orbSize = static_cast<int>(node["orbSize"].Integer());
		result.badgeSize = static_cast<int>(node["badgeSize"].Integer());
		result.swirl = tideSwirlLayout(node["swirl"]);
		for(const auto tide : tides::CYCLE)
		{
			const auto & row = node["tides"][std::string(tides::tideKey(tide))];
			auto & style = result.styles[static_cast<size_t>(tide)];
			style.name = row["name"].String();
			style.orb = row["orb"].String();
			style.swirl = row["swirl"].String();
			style.badge = row["badge"].String();
			style.fallbackAnimation = row["fallback"]["animation"].String();
			style.fallbackFrame = static_cast<int>(row["fallback"]["frame"].Integer());
			const auto & rgb = row["color"].Vector();
			style.color = rgb.size() == 3 ? ColorRGBA(static_cast<uint8_t>(rgb[0].Integer()), static_cast<uint8_t>(rgb[1].Integer()),
				static_cast<uint8_t>(rgb[2].Integer()), 255)
				: ColorRGBA(255, 255, 255, 255);
		}
		return result;
	}();
	return config;
}

/// Match the renderer's image lookup order for packed module images.
bool tideArtPacked(const std::string & stem)
{
	if(stem.empty())
		return false;
	const auto image = ImagePath::builtin(stem);
	const auto * resources = CResourceHandler::get();
	return resources->existsResource(image.addPrefix("SPRITES/")) || resources->existsResource(image.addPrefix("DATA/"))
		|| resources->existsResource(image);
}

std::shared_ptr<IImage> tideStockIcon(Tide tide)
{
	const auto & shown = style(tide);
	return ENGINE->renderHandler().loadImage(AnimationPath::builtin(shown.fallbackAnimation), shown.fallbackFrame, 0,
		EImageBlitMode::COLORKEY);
}

const char * tideRankName(int rank)
{
	switch(rank)
	{
		case 1: return "Basic";
		case 2: return "Advanced";
		case 3: return "Expert";
		default: return "";
	}
}

std::string tidePercent(int value)
{
	return std::to_string(value) + "%";
}

std::string tideSigned(int value)
{
	return (value >= 0 ? "+" : "") + std::to_string(value);
}

void describeTideBonus(const Bonus & bonus, UnitReadout & readout)
{
	const bool confluence = bonus.stacking.ends_with(":confluence");
	const bool ebb = bonus.stacking.ends_with(":ebb");
	const int value = static_cast<int>(bonus.val);
	switch(bonus.type)
	{
		case BonusType::GENERAL_DAMAGE_PREMY:
			readout.effects.push_back(tideSigned(value) + "% damage" + (confluence ? " (Confluence, rest of combat)" : ""));
			break;
		case BonusType::STACKS_INITIATIVE:
			readout.effects.push_back(tideSigned(value) + "% Initiative");
			break;
		case BonusType::STACKS_SPEED:
			readout.effects.push_back(tideSigned(value) + " Speed");
			break;
		case BonusType::PRIMARY_SKILL:
			readout.effects.push_back(tideSigned(value)
				+ (bonus.subtype == BonusSubtypeID(PrimarySkill::ATTACK) ? " Attack" : " Defense"));
			break;
		case BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS:
			readout.effects.push_back("+" + tidePercent(resistance::bridgedValue(bonus) / 100) + " Melee and Ranged Resistance" + (ebb ? " (Ebb)" : ""));
			break;
		case BonusType::SPELL_DAMAGE_REDUCTION:
			readout.effects.push_back("+" + tidePercent(value) + " Magic Resistance" + (ebb ? " (Ebb)" : ""));
			break;
		case BonusType::ADDITIONAL_RETALIATION:
			readout.effects.push_back(tideSigned(value) + " retaliation this round");
			break;
		case BonusType::NO_DISTANCE_PENALTY:
			readout.effects.push_back("Gale Strike: no range penalty");
			break;
		default:
			break;
	}
}
}

const Style & style(Tide tide)
{
	return tidePresentationConfig().styles[static_cast<size_t>(tide)];
}

int orbSize()
{
	return tidePresentationConfig().orbSize;
}

int badgeSize()
{
	return tidePresentationConfig().badgeSize;
}

std::shared_ptr<IImage> loadOrb(Tide tide, bool & authored)
{
	authored = tideArtPacked(style(tide).orb);
	if(authored)
		return ENGINE->renderHandler().loadImage(ImagePath::builtin(style(tide).orb), EImageBlitMode::COLORKEY);
	return tideStockIcon(tide);
}

const TideOrbTimeline::Layout & swirlLayout()
{
	return tidePresentationConfig().swirl;
}

std::shared_ptr<IImage> loadOrbSwirl(Tide tide)
{
	if(!tideArtPacked(style(tide).swirl))
		return nullptr;
	auto sheet = ENGINE->renderHandler().loadImage(ImagePath::builtin(style(tide).swirl), EImageBlitMode::COLORKEY);
	const auto & layout = swirlLayout();
	const Point expected(std::max(layout.idleFrames, layout.enterFrames) * orbSize(), 2 * orbSize());
	if(sheet && sheet->dimensions() == expected)
		return sheet;
	logGlobal->warn("Elemental Tides swirl sheet '%s' does not have the configured %dx%d layout; the still orb is shown",
		style(tide).swirl, expected.x, expected.y);
	return nullptr;
}

std::shared_ptr<IImage> loadBadge(Tide tide)
{
	if(tideArtPacked(style(tide).badge))
		return ENGINE->renderHandler().loadImage(ImagePath::builtin(style(tide).badge), EImageBlitMode::COLORKEY);
	auto image = tideStockIcon(tide);
	if(image)
		image->scaleTo(Point(badgeSize(), badgeSize()), EScalingAlgorithm::BILINEAR);
	return image;
}

std::shared_ptr<IImage> loadStatusIcon(Tide tide)
{
	return tideStockIcon(tide);
}

std::string statusLine(Tide tide)
{
	return style(tide).name + " Tide \xE2\x80\x94 next: " + style(tides::nextTide(tide)).name;
}

std::string effectText(Tide tide, int rank)
{
	rank = std::clamp(rank, 1, 3);
	using C = tides::Coefficients;
	switch(tide)
	{
		case Tide::FIRE:
			return "Fire and Plasma Elementals deal +" + tidePercent(C::fireDamagePercent[rank]) + " damage.";
		case Tide::AIR:
			return "Air and Storm Elementals gain +" + tidePercent(C::airInitiativePercent[rank]) + " Initiative, +"
				+ std::to_string(C::airAttack[rank]) + " Attack and +" + std::to_string(C::airSpeed[rank]) + " Speed.";
		case Tide::WATER:
			return "Water and Ice Elementals gain +" + std::to_string(C::waterDefense[rank])
				+ " Defense, and their attacks slow the target's Speed and Initiative by "
				+ tidePercent(C::waterSlowPercent[rank]) + " until its next activation.";
		case Tide::EARTH:
			return "Earth and Magma Elementals gain +"
				+ tidePercent(resistance::earthTideResistanceBasisPoints(C::earthPhysicalReductionBasisPoints[rank]) / 100)
				+ " Melee and Ranged Resistance, +" + std::to_string(resistance::earthTideDefense(C::earthPhysicalReductionBasisPoints[rank]))
				+ " Defense and one additional retaliation.";
	}
	return {};
}

std::string popupText(const CBattleInfoCallback & battle, Tide tide)
{
	std::string text = "{" + style(tide).name + " Tide}\n\nEach round brings the next tide: Fire, Air, Water, Earth.";
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto * hero = battle.getBattle() ? battle.getBattle()->getSideHero(side) : nullptr;
		const auto profile = tides::captureProfile(hero);
		if(!hero || profile.rank <= 0)
			continue;
		text += "\n\n" + LIBRARY->generaltexth->translate(hero->getNameTextID()) + " ("
			+ tideRankName(profile.rank) + "): " + effectText(tide, profile.rank);
	}
	text += "\n\nNext round: " + style(tides::nextTide(tide)).name + " Tide.";
	return text;
}

Tide UnitReadout::iconTide() const
{
	if(tide)
		return *tide;
	return slowPercent > 0 ? Tide::WATER : Tide::FIRE;
}

UnitReadout forUnit(const battle::Unit & unit)
{
	UnitReadout readout;
	if(!unit.alive())
		return readout;
	readout.tide = tides::ridingTide(unit, 0);
	if(readout.tide)
		readout.strength = tides::ridingStrength(unit, *readout.tide);
	if(const auto owned = unit.getBonuses(CSelector(tides::isTideBonus), "newHorizonsElementalTidesReadout"))
		for(const auto & bonus : *owned)
			describeTideBonus(*bonus, readout);
	if(const auto debuffs = unit.getBonuses(CSelector(tides::isTideDebuff), "newHorizonsElementalTidesDebuffs"))
		for(const auto & bonus : *debuffs)
		{
			const int percent = static_cast<int>(-bonus->val);
			if(bonus->stacking.ends_with(":slow"))
				readout.slowPercent = std::max(readout.slowPercent, percent);
			else if(bonus->stacking.ends_with(":emberWake"))
				readout.emberWakePercent = std::max(readout.emberWakePercent, percent);
		}
	if(!readout.tide)
		readout.effects.clear();
	return readout;
}

std::string tooltip(const UnitReadout & readout)
{
	if(!readout.shown())
		return {};
	std::string text;
	if(readout.tide)
	{
		text = "In the " + style(*readout.tide).name + " Tide";
		if(readout.strength < 100)
			text += " (" + tidePercent(readout.strength) + " strength)";
		text += "\n\nUntil this round ends:";
		for(const auto & effect : readout.effects)
			text += "\n" + effect;
	}
	if(readout.slowPercent > 0)
		text += std::string(text.empty() ? "" : "\n\n") + "Slowed by the tide: -" + tidePercent(readout.slowPercent)
			+ " Speed and Initiative until its next activation.";
	if(readout.emberWakePercent > 0)
		text += std::string(text.empty() ? "" : "\n\n") + "Ember Wake: -" + tidePercent(readout.emberWakePercent)
			+ " Defense until its next activation.";
	return text;
}
}
