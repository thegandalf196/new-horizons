/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceMagicSources.h"

#include "../CBattleInfoCallback.h"
#include "../ConsecratedArms.h"
#include "../CurrentFireBasis.h"
#include "../NewHorizonsCommandResources.h"
#include "../NewHorizonsWarcast.h"
#include "../Unit.h"
#include "../../GameLibrary.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../texts/CGeneralTextHandler.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
// id, name, English label
constexpr std::array<MagicSourceRow, static_cast<size_t>(MagicSource::COUNT)> MAGIC_SOURCE_ROWS{{
	{MagicSource::HOLD_THE_LINE, "order.holdTheLine.magic", "Hold the Line!"},
	{MagicSource::SPELLWARD, "warcasting.spellward", "Spellward"},
	{MagicSource::WARDED_RANKS, "warcast.wardedRanks", "Warded Ranks"},
	{MagicSource::WATER_VEIL, "elementalRebirth.waterVeil", "Water Veil"},
	{MagicSource::BONEWARD, "necromancy.boneward", "Boneward"},
	{MagicSource::UNBROKEN_RANKS, "command.unbrokenRanks.magic", "Unbroken Ranks"},
	{MagicSource::AURA_OF_RESISTANCE, "unicorn.aura", "Aura of Resistance"},
	{MagicSource::STEADFAST_SOUL, "divineMandate.steadfastSoul", "Steadfast Soul"},
}};

/// The strongest adjacent aura only; the bearer of an aura is not covered by
/// its own. The Unicorn's aura is 15 and Clancy's specialty adds 10 to it.
int64_t magicSourceAuraBasisPoints(const CBattleInfoCallback & battle, const battle::Unit & target)
{
	int64_t strongest = 0;
	for(const auto * neighbour : battle.battleAdjacentUnits(&target))
		if(neighbour && neighbour != &target && neighbour->alive() && neighbour->unitSide() == target.unitSide()
			&& neighbour->hasBonusOfType(BonusType::SPELL_RESISTANCE_AURA))
		{
			const int value = neighbour->valOfBonuses(BonusType::SPELL_RESISTANCE_AURA);
			strongest = std::max<int64_t>(strongest, value > 0 ? int64_t{value} * 100 : 1500);
		}
	return strongest;
}

template<typename Emit>
void magicSourcesVisit(const CBattleInfoCallback & battle, const battle::Unit & target, Emit && emit)
{
	using enum MagicSource;
	const auto give = [&emit](MagicSource source, int64_t basisPoints)
	{
		if(basisPoints > 0)
			emit(source, static_cast<int32_t>(std::min<int64_t>(basisPoints, EFFECTIVE_CAP_BASIS_POINTS)));
	};
	// Iron Discipline: half of the Order's value, so at most 10.
	give(HOLD_THE_LINE, std::min(1000, battle.battleGetHoldTheLineMagicalReductionBasisPoints(&target)));
	const auto * hero = battle.battleGetOwnerHero(&target);
	// 10; 15 with Master Spellward.
	if(newHorizonsMagicalAbilityDamage::spellwardReductionBasisPoints(hero) > 0)
		give(SPELLWARD, hero->getMasterSpellwardExtraBasisPoints(1000) > 0 ? 1500 : 1000);
	give(WARDED_RANKS, newHorizonsWarcast::wardedRanksBasisPoints(battle, &target) > 0 ? 1000 : 0);
	// 15 against all magical damage, abilities included.
	give(WATER_VEIL, target.elementalAttunementPassives().spellReductionBasisPoints > 0 ? 1500 : 0);
	// 30, whichever older variant the Skeletons carry: the rejection chance or the reduction.
	const auto & necromancy = target.necromancyCombatPassives();
	give(BONEWARD, necromancy.magicResistancePercent > 0 || necromancy.magicalReductionPercent > 0 ? 3000 : 0);
	// The spell half of Unbroken Ranks and of the Warfare reduction: 10 inside
	// the statistic, where the older rules took a fifth off after everything.
	give(UNBROKEN_RANKS, newHorizonsCommand::unbrokenRanks(battle, &target) ? 1000 : 0);
	give(AURA_OF_RESISTANCE, magicSourceAuraBasisPoints(battle, target));
	// 10 + 0.05 per point of Faith, at most 25, while the prayer lasts.
	give(STEADFAST_SOUL, consecratedArms::prayerValues(target, consecratedArms::Prayer::STEADFAST_SOUL).resistanceBP);
}
}

const MagicSourceRow & row(MagicSource source)
{
	return MAGIC_SOURCE_ROWS.at(static_cast<size_t>(source));
}

void visitMagicSources(const CBattleInfoCallback & battle, const battle::Unit & target, const MagicSourceVisitor & visitor)
{
	magicSourcesVisit(battle, target, visitor);
}

int64_t magicSituationalBasisPoints(const CBattleInfoCallback & battle, const battle::Unit & target)
{
	int64_t result = 0;
	magicSourcesVisit(battle, target, [&result](MagicSource, int32_t basisPoints) { result += basisPoints; });
	return result;
}

void appendMagicSituationalSources(const CBattleInfoCallback & battle, const battle::Unit & target, std::vector<Source> & sources)
{
	magicSourcesVisit(battle, target, [&sources](MagicSource source, int32_t basisPoints)
	{
		Source named;
		// 'R' << 8 | 0x80: custom source numbers beside the physical rows.
		named.sourceId = BonusSourceID(BonusCustomSource(0x5280 + static_cast<int32_t>(source)));
		named.label = magicSourceLabel(source);
		named.basisPoints = basisPoints;
		named.situational = true;
		sources.push_back(std::move(named));
	});
}

std::string magicSourceLabel(MagicSource source)
{
	const auto & entry = row(source);
	const std::string textId = "newHorizons.resistance.source." + std::string(entry.name);
	if(LIBRARY && LIBRARY->generaltexth && LIBRARY->generaltexth->identifierExists(TextIdentifier(textId)))
		return LIBRARY->generaltexth->translate(textId);
	return std::string(entry.label);
}
}

VCMI_LIB_NAMESPACE_END
