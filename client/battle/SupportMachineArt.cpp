/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SupportMachineArt.h"

#include "render/Canvas.h"
#include "render/Colors.h"
#include "render/EFont.h"
#include "render/IFont.h"

#include "../../lib/CStack.h"
#include "../../lib/battle/BattleHex.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace supportMachineArt
{
AnimationPath variant(const CBattleInfoCallback & battle, const CStack & stack)
{
	const bool cart = stack.isAmmoCart();
	if(!cart && !stack.isFirstAidTent())
		return {};
	const auto * hero = battle.battleGetFightingHero(stack.unitSide());
	const auto * machine = hero ? hero->getArt(cart ? ArtifactPosition::MACH2 : ArtifactPosition::MACH3) : nullptr;
	return machine ? machine->getType()->getBattleAnimation() : AnimationPath();
}

std::optional<FrameRegistration> registration(const AnimationPath & variant)
{
	if(variant.empty())
		return std::nullopt;
	const auto path = variant.addPrefix("SPRITES/").toType<EResType::JSON>();
	if(!CResourceHandler::get()->existsResource(path))
		return std::nullopt;
	const JsonNode descriptor(path);
	const auto & margins = descriptor["margins"];
	if(!margins.isStruct() || !descriptor["width"].isNumber() || !descriptor["height"].isNumber())
		return std::nullopt;
	FrameRegistration result{Point(margins["left"].Integer(), margins["top"].Integer()),
		Point(descriptor["width"].Integer(), descriptor["height"].Integer())};
	if(result.margins.x < 0 || result.margins.y < 0 || result.canvas.x <= 0 || result.canvas.y <= 0)
		return std::nullopt;
	return result;
}

std::string markerText(const battle::Unit & unit)
{
	if(!supportMachineMarkers::isMarkerMachine(unit) || !unit.alive())
		return {};
	return std::to_string(unit.getFirstHPleft()) + "/" + std::to_string(unit.getMaxHealth());
}

void drawMarkers(Canvas & canvas, const Rect & hexRect, const battle::Unit & unit)
{
	const auto text = markerText(unit);
	if(text.empty())
		return;
	const Rect badge = battleCountLayout::markerBadge(hexRect.center());
	canvas.drawColor(badge, ColorRGBA(32, 20, 12, 235));
	canvas.drawBorder(badge, ColorRGBA(220, 184, 105, 255));
	canvas.drawText(badge.center(), EFonts::FONT_TINY, Colors::WHITE, ETextAlignment::CENTER, text);
}

BattleHex amountTile(const CStack & stack, const BattleHex & location)
{
	return supportMachineMarkers::isMarkerMachine(stack) ? BattleHex(BattleHex::HEX_AFTER_ALL) : location;
}
}
