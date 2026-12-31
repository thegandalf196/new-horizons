/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemVictoryRewards.h"

#include "NewHorizonsRaisedArmy.h"

#include "../CGameHandler.h"

#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/CBattleInfoEssentials.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/entities/hero/HomelandRegalia.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"

namespace itemVictoryRewards
{
int64_t goldForFallen(const CGHeroInstance & winner, const BattleResult & result)
{
	const auto offers = winner.getBonusesOfType(BonusType::GOLD_FROM_FALLEN_ENEMIES);
	if(offers->empty())
		return 0;
	int64_t price = 0;
	for(const auto & [creature, count] : result.casualties.at(CBattleInfoEssentials::otherSide(result.winner)))
		if(count > 0 && creature.hasValue())
			price += int64_t{creature.toCreature()->getRecruitCost(EGameResID::GOLD)} * count;
	int64_t gold = 0;
	for(const auto & offer : *offers)
	{
		const int64_t most = offer->parameters ? offer->parameters->toNumber() : std::numeric_limits<int32_t>::max();
		gold += std::clamp<int64_t>(price * offer->val / 100, 0, most);
	}
	return gold;
}

int32_t movementForQuickVictory(const CGHeroInstance & winner, int32_t rounds)
{
	if(winner.hasBonusOfType(BonusType::QUICK_VICTORY_USED))
		return 0;
	int32_t result = 0;
	const auto offers = winner.getBonusesOfType(BonusType::QUICK_VICTORY_MOVEMENT);
	for(const auto & offer : *offers)
		if(!offer->parameters || rounds <= offer->parameters->toNumber())
			result += offer->val;
	return std::min(result, std::max(0, winner.movementPointsLimit() - winner.movementPointsRemaining()));
}

CreatureLoss returning(const CGHeroInstance & winner, const BattleResult & result)
{
	const int64_t percent = std::clamp(winner.valOfBonuses(BonusType::LOSSES_RETURN), 0, 100);
	CreatureLoss worst;
	int64_t most = 0;
	if(percent <= 0)
		return worst;
	for(const auto & [creature, count] : result.casualties.at(result.winner))
	{
		if(count <= 0 || !creature.hasValue() || creature.toCreature()->special)
			continue;
		if(const int64_t value = int64_t{creature.toCreature()->getAIValue()} * count; value > most)
		{
			most = value;
			worst = {creature, static_cast<int32_t>(count * percent / 100)};
		}
	}
	return worst;
}

std::vector<CreatureLoss> smallOnesReturning(const CGHeroInstance & winner, const BattleResult & result)
{
	std::vector<CreatureLoss> returned;
	const auto offers = winner.getBonusesOfType(BonusType::SMALL_LOSSES_RETURN);
	if(offers->empty())
		return returned;
	for(const auto & [creature, count] : result.casualties.at(result.winner))
	{
		if(count <= 0 || !creature.hasValue() || creature.toCreature()->special)
			continue;
		int64_t percent = 0;
		for(const auto & offer : *offers)
			if(!offer->parameters || creature.toCreature()->getLevel() <= offer->parameters->toNumber())
				percent += offer->val;
		if(const int64_t back = count * std::clamp<int64_t>(percent, 0, 100) / 100; back > 0)
			returned.push_back({creature, static_cast<int32_t>(back)});
	}
	return returned;
}

std::vector<CreatureLoss> beastsReturning(const CGHeroInstance & winner, const BattleResult & result)
{
	std::vector<CreatureLoss> returned;
	if(!homelandRegalia::worn(&winner) || winner.getPerkSkillRank("new-horizons:bulwarkOfTheMire") <= 0)
		return returned;
	for(const auto & [creature, count] : result.casualties.at(result.winner))
	{
		if(count <= 0 || !creature.hasValue() || creature.toCreature()->special || creature.toCreature()->getFactionID() != FactionID::FORTRESS)
			continue;
		if(const int64_t back = int64_t{count} * homelandRegalia::BEASTS_RETURN_PERCENT / 100; back > 0)
			returned.push_back({creature, static_cast<int32_t>(back)});
	}
	return returned;
}

int32_t skeletonsFromFallen(const CGHeroInstance & winner, const BattleResult & result)
{
	const int64_t percent = std::clamp(winner.valOfBonuses(BonusType::FALLEN_BECOME_SKELETONS), 0, 100);
	int64_t skeletons = 0;
	if(percent <= 0)
		return 0;
	for(const auto & [creature, count] : result.casualties.at(result.winner))
	{
		if(count <= 0 || !creature.hasValue() || creature.toCreature()->special
			|| !creature.toCreature()->hasBonusOfType(BonusType::LIVING))
			continue;
		const bool survives = std::ranges::any_of(winner.Slots(), [&creature](const auto & slot)
		{
			return slot.second->getCreatureID() == creature;
		});
		if(!survives)
			skeletons += count * percent / 100;
	}
	return static_cast<int32_t>(skeletons);
}

namespace
{
/// Creatures join only as far as the army has a place and the Leadership for them.
void join(CGameHandler & handler, const CGHeroInstance & winner, const CreatureLoss & joining, const std::string & textID)
{
	if(joining.count <= 0)
		return;
	const auto plan = newHorizonsNecromancy::planRaisedArmy(winner, {{joining.creature, joining.count}});
	if(!plan || plan->empty())
		return;
	int64_t joined = 0;
	for(const auto & addition : *plan)
		joined += addition.count;
	newHorizonsNecromancy::applyRaisedArmy(handler, winner, *plan);
	InfoWindow notice;
	notice.player = winner.getOwner();
	notice.text.appendTextID(textID);
	notice.text.replaceNumber(joined);
	notice.text.replaceName(joining.creature, joined);
	notice.components.emplace_back(ComponentType::CREATURE, joining.creature, static_cast<int32_t>(joined));
	handler.showInfoDialog(&notice);
}

void tell(CGameHandler & handler, const CGHeroInstance & winner, const std::string & textID, int64_t amount, const std::optional<Component> & picture)
{
	InfoWindow notice;
	notice.player = winner.getOwner();
	notice.text.appendTextID(textID);
	notice.text.replaceTextID(winner.getNameTextID());
	notice.text.replaceNumber(amount);
	if(picture)
		notice.components.push_back(*picture);
	handler.showInfoDialog(&notice);
}
}

void grant(CGameHandler & handler, const CGHeroInstance & winner, const BattleResult & result, int32_t rounds)
{
	if(!winner.getOwner().isValidPlayer())
		return;
	if(const auto gold = goldForFallen(winner, result); gold > 0)
	{
		handler.giveResource(winner.getOwner(), EGameResID::GOLD, static_cast<int>(gold));
		tell(handler, winner, "new-horizons.artifact.goldFromFallen", gold,
			Component(ComponentType::RESOURCE, GameResID(GameResID::GOLD), static_cast<int>(gold)));
	}
	if(const auto movement = movementForQuickVictory(winner, rounds); movement > 0)
	{
		// The marker comes first: a victory that follows at once brings nothing more.
		GiveBonus marker(GiveBonus::ETarget::OBJECT, winner.id, Bonus(BonusDuration::ONE_DAY,
			BonusType::QUICK_VICTORY_USED, BonusSource::OTHER, 1, BonusSourceID()));
		handler.giveHeroBonus(&marker);
		SetMovePoints restore(winner.id, winner.movementPointsRemaining() + movement);
		handler.sendAndApply(restore);
		tell(handler, winner, "new-horizons.artifact.quickVictory", movement, std::nullopt);
	}
	join(handler, winner, returning(winner, result), "new-horizons.artifact.lossesReturn");
	for(const auto & kind : smallOnesReturning(winner, result))
		join(handler, winner, kind, "new-horizons.artifact.smallLossesReturn");
	for(const auto & kind : beastsReturning(winner, result))
		join(handler, winner, kind, "new-horizons.artifact.beastsReturn");
	join(handler, winner, {CreatureID(CreatureID::decode("core:skeleton")), skeletonsFromFallen(winner, result)},
		"new-horizons.artifact.fallenSkeletons");
}
}
