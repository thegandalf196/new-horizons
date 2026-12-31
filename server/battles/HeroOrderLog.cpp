/*
 * HeroOrderLog.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroOrderLog.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/battle/HeroCommandRules.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsOffense.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/MetaString.h"

const char * heroOrderDisplayName(HeroCommand command)
{
	switch(command)
	{
		case HeroCommand::HOLD_THE_LINE: return "Hold the Line";
		case HeroCommand::PRESS_THE_ATTACK: return "Press the Attack";
		case HeroCommand::SPREAD_OUT: return "Spread Out";
		case HeroCommand::VOLLEY: return "Volley";
		case HeroCommand::SECOND_WIND: return "Second Wind";
		case HeroCommand::FOCUS_FIRE: return "Focus Fire";
		case HeroCommand::FEINT: return "Feint";
		case HeroCommand::STAND_READY: return "Stand Ready";
		default: return "Order";
	}
}

namespace
{
void appendHeroOrderTarget(MetaString & line, const CBattleInfoCallback & battle, uint32_t unitId)
{
	const auto * target = battle.battleGetUnitByID(unitId);
	if(!target)
		return;
	line.appendRawString(" %s");
	target->addNameReplacement(line);
}

/// "... +25% ..." and the like: `before`, the percentage, `after`.
void appendPercent(MetaString & line, const char * before, int percent, const char * after)
{
	line.appendRawString(before);
	line.appendNumber(percent);
	line.appendRawString(after);
}

void appendIronDiscipline(MetaString & line, const HeroOrderState & state)
{
	if(state.holdMagicalReductionBasisPoints <= 0)
		return;
	// Iron Discipline gives half the stance's value, at most 10 Magic Resistance.
	const int magic = std::min(1000, static_cast<int>(state.holdMagicalReductionBasisPoints));
	line.appendRawString(" Iron Discipline adds +");
	line.appendNumber(magic / 100);
	const int remainder = magic % 100;
	if(remainder != 0)
	{
		line.appendRawString(".");
		if(remainder < 10)
			line.appendRawString("0");
		line.appendNumber(remainder % 10 == 0 ? remainder / 10 : remainder);
	}
	line.appendRawString("% Magic Resistance to them.");
}

/// The issuance-captured efficiency terms an Order carries beyond the hero's own.
void appendCapturedEfficiencyTerms(MetaString & line, const HeroOrderState & state)
{
	if(state.sacredCommandEfficiencyBonusPercent > 0)
	{
		line.appendRawString(" Sacred Command adds +");
		line.appendNumber(state.sacredCommandEfficiencyBonusPercent);
		line.appendRawString(" percentage points to attribute-derived efficiency.");
	}
	if(state.knightlySequenceEfficiencyBonusPercent > 0)
	{
		line.appendRawString(" Knightly Sequence adds +");
		line.appendNumber(state.knightlySequenceEfficiencyBonusPercent);
		line.appendRawString(" additional percentage points to attribute-derived efficiency.");
	}
	if(state.staffbreakerEfficiencyBonusPercent > 0)
	{
		line.appendRawString(" ");
		line.appendTextID("new-horizons.heroSpecialty.staffbreaker.orderLog");
		line.replaceNumber(state.staffbreakerEfficiencyBonusPercent);
	}
}
}

MetaString heroOrderLogLine(const CBattleInfoCallback & battle, BattleSide side,
	const HeroOrderState & state)
{
	const auto * hero = battle.battleGetFightingHero(side);
	MetaString line = hero
		? MetaString::createFromTextID(hero->getNameTextID())
		: MetaString::createFromRawString("Hero");
	line.appendRawString(": ");
	line.appendRawString(heroOrderDisplayName(state.command));
	line.appendRawString("!");

	appendCapturedEfficiencyTerms(line, state);

	const auto values = battle.battleGetCommandValues(side, state.command, state.primaryTargetUnitId)
		.value_or(heroCommands::CommandValues{});
	if(heroCommands::needsTarget(state.command))
	{
		line.appendRawString(" Target:");
		appendHeroOrderTarget(line, battle, state.primaryTargetUnitId);
		line.appendRawString(".");
	}
	switch(state.command)
	{
		case HeroCommand::HOLD_THE_LINE:
			appendPercent(line, " Stacks that hold position gain ", values.percent, "% Melee and Ranged Resistance;");
			appendPercent(line, " the army deals ", values.pricePercent, "% less damage.");
			appendIronDiscipline(line, state);
			break;
		case HeroCommand::PRESS_THE_ATTACK:
			appendPercent(line, " Melee attacks deal ", values.percent, "% more damage;");
			appendPercent(line, " the army takes ", values.pricePercent, "% more physical damage.");
			break;
		case HeroCommand::SPREAD_OUT:
			appendPercent(line, " The army takes ", values.percent, "% less damage from shots and hero spells,");
			appendPercent(line, " and ", values.pricePercent, "% more from melee attacks.");
			break;
		case HeroCommand::VOLLEY:
			appendPercent(line, " Shooters that hold position deal ", values.percent, "% more damage with shots;");
			appendPercent(line, " the army takes ", values.pricePercent, "% more damage from shots and hero spells.");
			break;
		case HeroCommand::SECOND_WIND:
			appendPercent(line, " It acts once more this round at ", values.percent, "% damage.");
			break;
		case HeroCommand::FOCUS_FIRE:
			appendPercent(line, " Attacks on it deal ", values.percent, "% more damage this round.");
			break;
		case HeroCommand::FEINT:
			appendPercent(line, " Its attacks are not retaliated and deal ", values.percent, "% more damage this round.");
			break;
		case HeroCommand::STAND_READY:
			appendPercent(line, " It strikes first when attacked in melee this round, at ", values.percent, "% damage.");
			if(hero && hero->hasActivePerk(newHorizonsOffense::SKILL, newHorizonsOffense::VENGEANCE))
				line.appendRawString(" Vengeance grants it one additional retaliation.");
			break;
		default:
			break;
	}
	return line;
}
