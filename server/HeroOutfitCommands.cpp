/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"

#include "../lib/CPlayerState.h"
#include "../lib/IGameSettings.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/entities/artifact/ArtifactUtils.h"
#include "../lib/entities/artifact/CArtifact.h"
#include "../lib/entities/artifact/CArtifactInstance.h"
#include "../lib/entities/artifact/HeroOutfits.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/networkPacks/PacksForClient.h"

#define OUTFIT_COMPLAIN_RET_FALSE_IF(cond, txt) do { if(cond) { complain(txt); return false; } } while(0)

// Two commands dress a hero in many items at once: the switch between the two outfits of a hero, and
// the costumes of a player, which name kinds of items for any hero. Both follow one plan.

namespace
{
void addLine(MetaString & text, const char * id, const char * kind, const std::string & number, const CGHeroInstance & hero, int count)
{
	if(count <= 0)
		return;
	if(!text.empty())
		text.appendRawString("\n");
	text.appendTextID(id);
	text.replaceTextID(kind); // "outfit %s" or "costume %s"
	text.replaceRawString(number);
	text.replaceTextID(hero.getNameTextID());
	text.replaceNumber(count);
}
}

bool CGameHandler::dressHero(const PlayerColor & player, const CGHeroInstance & hero,
	const newHorizonsOutfits::Plan & plan, const char * kind, const std::string & number)
{
	InfoWindow notice;
	notice.player = player;
	const auto limit = gameInfo().getSettings().getInteger(EGameSettings::HEROES_BACKPACK_CAP);
	if(limit >= 0 && plan.backpackSize > static_cast<size_t>(limit) && plan.backpackSize > hero.artifactsInBackpack.size())
	{
		notice.text.appendTextID("new-horizons.outfit.backpackFull");
		notice.text.replaceTextID(hero.getNameTextID());
		notice.text.replaceTextID(kind);
		notice.text.replaceRawString(number);
		sendAndApply(notice);
		return false;
	}

	if(!plan.moves.empty())
	{
		BulkMoveArtifacts moves(player, hero.id, hero.id, false);
		moves.artsPack0 = plan.moves;
		const bool needsSpellbook = std::ranges::any_of(plan.moves, [&](const MoveArtifactInfo & move)
		{
			return ArtifactUtils::checkSpellbookIsNeeded(&hero, hero.getArt(move.srcPos)->getTypeId(), move.dstPos);
		});
		if(needsSpellbook)
			giveHeroNewArtifact(&hero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		sendAndApply(moves);
	}

	addLine(notice.text, "new-horizons.outfit.missing", kind, number, hero, plan.missing);
	addLine(notice.text, "new-horizons.outfit.unplaced", kind, number, hero, plan.unplaced);
	if(!notice.text.empty())
		sendAndApply(notice);
	return true;
}

bool CGameHandler::switchHeroOutfit(const PlayerColor & player, const ObjectInstanceID & heroID)
{
	const auto * hero = gameInfo().getHero(heroID);
	OUTFIT_COMPLAIN_RET_FALSE_IF(hero == nullptr, "switchHeroOutfit: wrong hero's ID");
	// An item on the cursor belongs to neither outfit.
	OUTFIT_COMPLAIN_RET_FALSE_IF(hero->artifactsTransitionPos.artifactID.hasValue(), "Cannot switch outfits while an item is being moved!");

	const auto taken = newHorizonsOutfits::wornNow(*hero);
	const auto & outfits = hero->getOutfits();
	const auto plan = newHorizonsOutfits::plan(*hero, outfits.other.value_or(taken));

	HeroOutfitChanged change;
	change.hero = heroID;
	change.outfits.secondWorn = !outfits.secondWorn;
	change.outfits.other = taken;
	if(dressHero(player, *hero, plan, "new-horizons.outfit.name", HeroOutfits::name(change.outfits.secondWorn)))
		sendAndApply(change);
	return true;
}

bool CGameHandler::saveArtifactsCostume(const PlayerColor & player, const ObjectInstanceID & heroID, uint32_t costumeIdx)
{
	const auto * artSet = gameState().getArtSet(heroID);
	OUTFIT_COMPLAIN_RET_FALSE_IF(artSet == nullptr, "saveArtifactsCostume: wrong hero's ID");

	ChangeArtifactsCostume costume(player, costumeIdx);
	for(const auto & slot : ArtifactUtils::commonWornSlots())
	{
		if(const auto slotInfo = artSet->getSlot(slot); slotInfo != nullptr && !slotInfo->locked)
			costume.costumeSet.emplace(slot, slotInfo->getArt()->getTypeId());
	}

	sendAndApply(costume);
	return true;
}

bool CGameHandler::switchArtifactsCostume(const PlayerColor & player, const ObjectInstanceID & heroID, uint32_t costumeIdx)
{
	const auto * hero = gameInfo().getHero(heroID);
	OUTFIT_COMPLAIN_RET_FALSE_IF(hero == nullptr, "switchArtifactsCostume: wrong hero's ID");
	const auto * playerState = gameInfo().getPlayerState(player);
	OUTFIT_COMPLAIN_RET_FALSE_IF(playerState == nullptr, "switchArtifactsCostume: wrong player");

	const auto costume = playerState->costumesArtifacts.find(costumeIdx);
	if(costume != playerState->costumesArtifacts.end())
		dressHero(player, *hero, newHorizonsOutfits::planKinds(*hero, costume->second), "new-horizons.outfit.costumeName", std::to_string(costumeIdx));
	return true;
}
