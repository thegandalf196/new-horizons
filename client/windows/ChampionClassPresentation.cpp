/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ChampionClassPresentation.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../widgets/Images.h"
#include "../../lib/entities/hero/ChampionClasses.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace championClassPresentation
{
namespace
{
constexpr uint8_t DIMMED_ALPHA = 110;
/// The experience picture among the stock attribute pictures.
constexpr size_t STOCK_FRAME = 4;

bool isPainted(const ImagePath & path)
{
	const auto * resources = CResourceHandler::get();
	return resources->existsResource(path) || resources->existsResource(path.addPrefix("SPRITES/"))
		|| resources->existsResource(path.addPrefix("DATA/"));
}
}

std::shared_ptr<CIntObject> icon(const newHorizonsHeroes::ChampionClass & champion, const Point & position, IconSize size, bool dimmed)
{
	const int side = static_cast<int>(size);
	const auto path = ImagePath::builtin(champion.icon + "_" + std::to_string(side));
	if(!isPainted(path))
		return std::make_shared<CAnimImage>(AnimationPath::builtin("PSKIL42"), STOCK_FRAME, Rect(position, Point(side, side)));
	auto picture = std::make_shared<CPicture>(path, position);
	if(dimmed)
		picture->setAlpha(DIMMED_ALPHA);
	return picture;
}

std::string name(const newHorizonsHeroes::ChampionClass & champion)
{
	return GAME->translator().translate(champion.nameTextID);
}

std::string description(const newHorizonsHeroes::ChampionClass & champion)
{
	return champion.description().toString(&GAME->translator());
}

std::string help(const newHorizonsHeroes::ChampionClass & champion)
{
	return "{" + name(champion) + "}\n\n" + description(champion);
}

std::string state(const CGHeroInstance & hero, const newHorizonsHeroes::ChampionClass & champion)
{
	if(const auto * chosen = hero.getChampionClass())
		return GAME->translator().translate(chosen->id == champion.id
			? "new-horizons.championClass.chosen" : "new-horizons.championClass.notChosen");
	MetaString text;
	text.appendTextID("new-horizons.championClass.atLevel");
	text.replaceTokenNumber("%LEVEL%", hero.getChampionClassRules()->level);
	return text.toString(&GAME->translator());
}
}
