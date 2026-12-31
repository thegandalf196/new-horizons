/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../client/battle/NewHorizonsOrderPresentation.h"
#include "../../client/render/TextColorTag.h"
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

namespace
{
/// Fails for what a player would see as strange characters: a placeholder without its number, markup that the
/// client does not take for markup, or a character that the original fonts do not have.
void expectReadable(const std::string & text)
{
	SCOPED_TRACE(text);
	EXPECT_FALSE(text.empty());
	EXPECT_EQ(text.find("new-horizons."), std::string::npos) << "the identifier of a missing text";
	bool enclosed = false;
	for(size_t i = 0; i < text.size(); ++i)
	{
		const char symbol = text[i];
		EXPECT_TRUE(symbol == '\n' || (symbol >= ' ' && symbol <= '~')) << "at " << i;
		if(symbol == '%')
		{
			EXPECT_TRUE(i > 0 && text[i - 1] >= '0' && text[i - 1] <= '9') << "a number belongs before the % at " << i;
		}
		else if(symbol == '{')
		{
			EXPECT_FALSE(enclosed);
			enclosed = true;
			const auto color = textColorTag::at(text, i);
			EXPECT_TRUE(color.empty() || (color.size() == 7 && color[0] == '#')) << color;
			if(!color.empty())
				i += color.size() + 1;
		}
		else if(symbol == '}')
		{
			EXPECT_TRUE(enclosed);
			enclosed = false;
		}
		else
		{
			EXPECT_TRUE(symbol != '|' && symbol != '#') << "markup at " << i;
		}
	}
	EXPECT_FALSE(enclosed);
}
}

TEST(TextColorTagTest, ATagBelongsToItsOwnBrace)
{
	EXPECT_EQ(textColorTag::at("{#D69668|Price: +10%}", 0), "#D69668");
	EXPECT_EQ(textColorTag::at("{yellowBold|text}", 0), "yellowBold");
	EXPECT_EQ(textColorTag::at("{Volley}\n\nNow: +16%\n{#D69668|Price: +10%}", 0), "") << "not the tag of a later line";
	EXPECT_EQ(textColorTag::at("{Volley} {#D69668|Price}", 0), "");
	EXPECT_EQ(textColorTag::at("{", 0), "");
}

TEST(StancesAndOrdersTexts, ComposedTextsAreReadable)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	using namespace newHorizonsOrderPresentation;
	std::vector<HeroCommand> commands(shownStances.begin(), shownStances.end());
	commands.insert(commands.end(), shownOrders.begin(), shownOrders.end());
	for(const auto command : commands)
	{
		heroCommands::CommandValues values;
		values.percent = 16;
		values.pricePercent = heroCommands::isStance(command) ? 10 : 0;
		for(const int resistance : {0, 750})
		{
			values.magicResistanceBasisPoints = resistance;
			for(const auto & composed : {tile(command, values), hover(command, values), hover(command, {}), help(command, {}),
				help(command, values), help(command, values, text("badge.arrived")), shortName(command)})
				expectReadable(composed);
			if(heroCommands::isStance(command))
				expectReadable(inForce(command, values));
		}
	}
}
