/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/battle/NewHorizonsOrderPresentation.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/json/JsonNode.h"

/// The client would show the bare identifier of a text that is missing.
TEST(StancesAndOrdersTexts, EveryCommandHasEveryTextInBothCopies)
{
	const JsonNode source(JsonPath::builtin("config/newHorizonsCombatTexts"));
	const auto file = CResourceHandler::get("initial")->load(JsonPath::builtin("Mods/new-horizons/mod"))->readAll();
	const JsonNode module(reinterpret_cast<const std::byte *>(file.first.get()), file.second, "new-horizons/mod.json");
	const auto expectText = [&](const std::string & name)
	{
		const auto key = "new-horizons.combat.orders." + name;
		EXPECT_FALSE(source[key].String().empty()) << key;
		EXPECT_EQ(module["translations"][key].String(), source[key].String()) << key;
	};
	const auto expectTexts = [&](HeroCommand command, const std::vector<std::string> & parts)
	{
		for(const auto & part : parts)
			expectText(heroCommands::key(command) + "." + part);
	};
	for(const auto stance : newHorizonsOrderPresentation::shownStances)
		expectTexts(stance, {"name", "gain", "hover", "description", "now", "price", "nowPrice", "inForce"});
	for(const auto order : newHorizonsOrderPresentation::shownOrders)
		expectTexts(order, {"name", "gain", "hover", "description", "now"});
	for(const auto * name : {"pressTheAttack.short", "holdTheLine.ironDiscipline", "badge.stance", "badge.marked", "badge.moved",
		"badge.arrived", "badge.notShooter", "stanceDuration", "orderDuration", "reason.notEnabled", "reason.noHero",
		"reason.autofight", "reason.tactics", "reason.targeting", "reason.notYourTurn", "reason.spent", "reason.inForce",
		"reason.noTarget", "reason.noneActed", "reason.unavailable"})
		expectText(name);
}
