/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CCreatureWindow.h"
#include "CreatureUnitView.h"
#include "CreatureDefensePresentation.h"
#include "CreatureDamagePresentation.h"
#include "CreatureSupplementalStats.h"
#include "CreatureRangeText.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../CPlayerInterface.h"
#include "../widgets/Images.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/battle/resistance/ResistanceAttack.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../render/EFont.h"
#include "../widgets/TextControls.h"
#include "../../lib/texts/MetaString.h"

namespace
{
/// Casts granted only as an implementation seam (hidden bonuses, e.g. the Gnolls' Devour action)
/// are not a creature's spell charges: they get no Casts row.
bool showsCasts(const IBonusBearer & bearer)
{
	const auto casts = bearer.getBonuses(Selector::type()(BonusType::CASTS));
	return std::any_of(casts->begin(), casts->end(), [](const auto & bonus) { return !bonus->hidden && bonus->val > 0; });
}
}

void CStackWindow::MainSection::addStatLabel(EStat index, int64_t value1, int64_t value2)
{
	const auto title = statNames.at(static_cast<size_t>(index));
	const auto row = statRow(index);
	if(row == creatureStatLayout::NO_ROW)
		return;
	stats.push_back(std::make_shared<CLabel>(145, 32 + static_cast<int>(row) * 19, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, title));

	const bool useRange = value1 != value2;

	MetaString value = MetaString::createFromRawString(useRange ? statFormats.at(static_cast<size_t>(index)) : "%d");
	value.replaceNumber(value1);
	if(useRange)
		value.replaceNumber(value2);

	stats.push_back(std::make_shared<CLabel>(307, 48 + static_cast<int>(row) * 19, FONT_SMALL, ETextAlignment::BOTTOMRIGHT, Colors::WHITE, value.toString(&GAME->translator())));
}

void CStackWindow::MainSection::addStatLabel(EStat index, int64_t value)
{
	addStatLabel(index, value, value);
}

void CStackWindow::MainSection::addStatLabel(EStat index, const std::string & value)
{
	const auto title = statNames.at(static_cast<size_t>(index));
	const auto row = statRow(index);
	if(row == creatureStatLayout::NO_ROW)
		return;
	stats.push_back(std::make_shared<CLabel>(145, 32 + static_cast<int>(row) * 19, FONT_SMALL,
		ETextAlignment::TOPLEFT, Colors::WHITE, title));
	stats.push_back(std::make_shared<CLabel>(307, 48 + static_cast<int>(row) * 19, FONT_SMALL,
		ETextAlignment::BOTTOMRIGHT, Colors::WHITE, value));
}

bool CStackWindow::MainSection::statValueFits(EStat index, const std::string & value) const
{
	constexpr int nameLeft = 145;
	constexpr int valueRight = 307;
	constexpr int gap = 8;
	const auto font = ENGINE->renderHandler().loadFont(FONT_SMALL);
	const auto & name = statNames.at(static_cast<size_t>(index));
	return nameLeft + static_cast<int>(font->getStringWidth(name)) + gap
		<= valueRight - static_cast<int>(font->getStringWidth(value));
}

namespace
{
/// The captured magic rules the window reads: the battle's, else the hero's, else the game's.
const JsonNode & statMagicRules(const CStack * battleStack, const CGHeroInstance * hero)
{
	static const JsonNode noRules;
	if(battleStack && battleStack->getBattle())
		return battleStack->getBattle()->getMagicRules();
	if(hero)
		return hero->getMagicRules();
	const auto * callback = GAME->interface() ? GAME->interface()->cb.get() : nullptr;
	return callback ? callback->getMagicRules() : noRules;
}

constexpr std::array<std::pair<creatureStatLayout::Stat, const char *>, 3> resistanceRows{{
	{creatureStatLayout::Stat::PHYSICAL_PROTECTION, "new-horizons.combat.stat.meleeResistance"},
	{creatureStatLayout::Stat::MAGICAL_PROTECTION, "new-horizons.combat.stat.rangedResistance"},
	{creatureStatLayout::Stat::MAGICAL_RESISTANCE, "new-horizons.combat.stat.magicResistance"}
}};
}

void CStackWindow::MainSection::applyResistanceRules(const CStack * battleStack, const CGHeroInstance * hero)
{
	resistanceRules = showNewHorizonsStats && resistance::rulesActive(statMagicRules(battleStack, hero));
	if(!resistanceRules)
		return;
	// The three protection rows become Melee, Ranged and Magic Resistance.
	for(const auto & [stat, textId] : resistanceRows)
		statNames[static_cast<size_t>(stat)] = LIBRARY->generaltexth->translate(textId);
	statNames[static_cast<size_t>(EStat::ATTACK)] = LIBRARY->generaltexth->translate("new-horizons.combat.stat.meleeAttack");
}

void CStackWindow::MainSection::addAttackReadout(const CCreature & creature, const AFactionMember & subject, bool shooter)
{
	if(!resistanceRules)
	{
		addStatLabel(EStat::ATTACK, creature.getAttack(shooter), subject.getAttack(shooter));
		return;
	}
	// Melee Attack, and Ranged Attack below it for a creature that shoots.
	const auto translate = [](const std::string & id) { return LIBRARY->generaltexth->translate(id); };
	addStatLabel(EStat::ATTACK, creature.getAttack(false), subject.getAttack(false));
	attackAreas[0] = std::make_shared<LRClickableAreaWText>(Rect(114, statIconY(EStat::ATTACK) - 1, 194, 20),
		statNames[static_cast<size_t>(EStat::ATTACK)], translate("new-horizons.combat.stat.meleeAttack.help"));
	if(!shooter)
		return;
	addStatLabel(EStat::RANGED_ATTACK, creature.getAttack(true), subject.getAttack(true));
	attackAreas[1] = std::make_shared<LRClickableAreaWText>(Rect(114, statIconY(EStat::RANGED_ATTACK) - 1, 194, 20),
		statNames[static_cast<size_t>(EStat::RANGED_ATTACK)], translate("new-horizons.combat.stat.rangedAttack.help"));
}

size_t CStackWindow::MainSection::statRow(EStat index) const
{
	return showNewHorizonsStats ? rows[static_cast<size_t>(index)]
		: creatureStatLayout::row(index, showNewHorizonsStats, showLeadershipRows);
}

int CStackWindow::MainSection::statIconY(EStat index) const
{
	if(!showNewHorizonsStats)
		return creatureStatLayout::iconY(index, false, showLeadershipRows);
	const auto row = statRow(index);
	return row == creatureStatLayout::NO_ROW ? 0 : creatureStatLayout::rowIconY(row);
}

std::array<bool, creatureStatLayout::STAT_COUNT> CStackWindow::MainSection::usedStats(const CStackWindow * owner,
	bool showRank, bool showLeadershipRows)
{
	std::array<bool, creatureStatLayout::STAT_COUNT> used{};
	used.fill(true);
	const auto * battleStack = owner->info->stack;
	const auto * armyStack = owner->info->stackNode;
	const bool shooter = battleStack ? battleStack->isShooter()
		: armyStack && armyStack->hasBonusOfType(BonusType::SHOOTER) && armyStack->valOfBonuses(BonusType::SHOTS);
	const bool caster = battleStack ? battleStack->isCaster() && showsCasts(*battleStack) : armyStack && showsCasts(*armyStack);
	const auto set = [&used](EStat stat, bool value) { used[static_cast<size_t>(stat)] = value; };
	set(EStat::RANGED_ATTACK, shooter && resistance::rulesActive(statMagicRules(battleStack, owner->info->owner)));
	set(EStat::SHOTS, shooter);
	set(EStat::MANA, caster);
	set(EStat::HEALTH_LEFT, battleStack != nullptr);
	set(EStat::LEADERSHIP, showLeadershipRows);
	set(EStat::LEADERSHIP_EFFICIENCY, showLeadershipRows);
	set(EStat::RANK, showRank);
	return used;
}

int CStackWindow::MainSection::extraStatRows(const CStackWindow * owner, bool showNewHorizonsStats, bool showRank,
	bool showLeadershipRows)
{
	if(!showNewHorizonsStats)
		return 0;
	const auto used = usedStats(owner, showRank, showLeadershipRows);
	const auto count = static_cast<int>(std::count(used.begin(), used.end(), true));
	return std::max(0, count - creatureStatLayout::panelRows(true, showRank, showLeadershipRows));
}

void CStackWindow::MainSection::addDefenseReadout(const AFactionMember & creature,
	const AFactionMember & subject, bool ranged)
{
	const auto base = creatureDefensePresentation::query(creature, ranged);
	const auto current = creatureDefensePresentation::query(subject, ranged);
	addStatLabel(EStat::DEFENCE, base.physical, current.physical);
	if(current.physical == current.general)
		return;

	const auto physical = "Physical Defense: " + std::to_string(current.physical);
	const auto magical = "Defense against magical creature attacks: " + std::to_string(current.general);
	defenseArea = std::make_shared<LRClickableAreaWText>(
		Rect(114, 31 + static_cast<int>(statRow(EStat::DEFENCE)) * 19, 194, 19),
		physical + "; " + magical,
		physical + "\n" + magical + "\n\nPhysical-only Defense bonuses do not apply against magical creature attacks.");
}

void CStackWindow::MainSection::addRangeReadout(const battle::ShootingRange & range)
{
	const auto translate = [](const std::string & id) { return LIBRARY->generaltexth->translate(id); };
	addStatLabel(EStat::RANGE, creatureRangeText::format(range, translate("new-horizons.creature.stat.range.unlimited")));
	rangeArea = std::make_shared<LRClickableAreaWText>(
		Rect(114, 30 + static_cast<int>(statRow(EStat::RANGE)) * creatureStatLayout::ROW_HEIGHT, 194, 20),
		statNames[static_cast<size_t>(EStat::RANGE)], translate("new-horizons.creature.stat.range.help"));
}

void CStackWindow::MainSection::addDamageReadout(int64_t minimum, int64_t maximum, const CStack & battleStack)
{
	const auto attunement = battleStack.alive() ? battleStack.elementalAttunementPassives()
		: newHorizonsElementalAttunement::UnitPassives{};
	const bool ranged = battleStack.isShooter();
	const int percent = ranged ? attunement.rangedDamagePercent : attunement.meleeDamagePercent;
	if(!attunement.attuned || percent <= 0)
	{
		addStatLabel(EStat::DAMAGE, minimum, maximum);
		return;
	}
	const auto readout = creatureDamagePresentation::attuned(minimum, maximum, percent, ranged);
	addStatLabel(EStat::DAMAGE, readout.value);
	damageArea = std::make_shared<LRClickableAreaWText>(
		Rect(114, 30 + static_cast<int>(statRow(EStat::DAMAGE)) * creatureStatLayout::ROW_HEIGHT, 194, 20),
		readout.hover, readout.help);
}

void CStackWindow::MainSection::initializeStatMetadata()
{
	statNames =
	{
		LIBRARY->generaltexth->translate("core.priskill.0"), //ATTACK
		LIBRARY->generaltexth->translate("core.priskill.1"),//DEFENCE
		LIBRARY->generaltexth->allTexts[198],//SHOTS
		LIBRARY->generaltexth->allTexts[199],//DAMAGE

		LIBRARY->generaltexth->allTexts[388],//HEALTH
		LIBRARY->generaltexth->allTexts[200],//HEALTH_LEFT
		LIBRARY->generaltexth->zelp[441].first,//SPEED
		"Initiative",
		LIBRARY->generaltexth->translate("new-horizons.creature.stat.retaliations.name"),
		LIBRARY->generaltexth->translate("new-horizons.creature.stat.physicalProtection.name"),
		LIBRARY->generaltexth->translate("new-horizons.creature.stat.magicalProtection.name"),
		LIBRARY->generaltexth->translate("new-horizons.creature.stat.magicalResistance.name"),
		showNewHorizonsStats ? std::string("Casts") : LIBRARY->generaltexth->allTexts[399],//MANA: creature spell casts
		"Leadership Cost",
		"Leadership Efficiency",
		"Rank",
		LIBRARY->generaltexth->translate("new-horizons.combat.stat.rangedAttack"),
		LIBRARY->generaltexth->translate("new-horizons.creature.stat.range")
	};

	statFormats =
	{
		"%d (%d)",
		"%d (%d)",
		"%d (%d)",
		"%d - %d",

		"%d (%d)",
		"%d (%d)",
		"%d (%d)",
		"%d (%d)",
		"%s",
		"%s",
		"%s",
		"%s",
		"%d (%d)",
		"%s",
		"%s",
		"%s",
		"%d (%d)",
		"%s"
	};
}

void CStackWindow::MainSection::initializeStatIcons(bool showLeadership, bool showRank)
{
	static const std::array<std::string, 7> baseIconNames = {
		"stackWindow/iconAttack", "stackWindow/iconDefense", "stackWindow/iconShots", "stackWindow/iconDamage",
		"stackWindow/iconHealth", "stackWindow/iconHealthLeft", "stackWindow/iconSpeed"
	};
	const auto shown = [this](EStat stat) { return statRow(stat) != creatureStatLayout::NO_ROW; };
	for(size_t i = 0; i < baseIconNames.size(); i++)
		if(shown(static_cast<EStat>(i)))
			statIcons[i] = std::make_shared<CPicture>(ImagePath::builtin(baseIconNames[i]), 117, statIconY(static_cast<EStat>(i)));
	// Ranged Attack shares the Attack icon, and Range the Shots icon.
	if(showNewHorizonsStats && shown(EStat::RANGED_ATTACK))
		statIcons[static_cast<size_t>(EStat::RANGED_ATTACK)] = std::make_shared<CPicture>(
			ImagePath::builtin(baseIconNames[0]), 117, statIconY(EStat::RANGED_ATTACK));
	if(showNewHorizonsStats && shown(EStat::RANGE))
		statIcons[static_cast<size_t>(EStat::RANGE)] = std::make_shared<CPicture>(
			ImagePath::builtin(baseIconNames[2]), 117, statIconY(EStat::RANGE));


	if(showNewHorizonsStats)
	{
		const std::array<std::pair<EStat, const char *>, 5> additionalIcons{{
			{EStat::INITIATIVE, "stackWindow/iconInitiative"},
			{EStat::RETALIATIONS, "stackWindow/iconRetaliations"},
			{EStat::PHYSICAL_PROTECTION, "stackWindow/iconPhysicalResistance"},
			// Ranged Resistance under the Resistance rules shares the physical icon.
			{EStat::MAGICAL_PROTECTION, resistanceRules ? "stackWindow/iconPhysicalResistance" : "stackWindow/iconMagicalResistance"},
			{EStat::MAGICAL_RESISTANCE, "stackWindow/iconMagicalResistance"}
		}};
		for(const auto & [stat, path] : additionalIcons)
			statIcons[static_cast<size_t>(stat)] = std::make_shared<CPicture>(
				ImagePath::builtin(path), 117, statIconY(stat));
	}
	if(shown(EStat::MANA))
		statIcons[static_cast<size_t>(EStat::MANA)] = std::make_shared<CPicture>(
			ImagePath::builtin("stackWindow/iconMana"), 117, statIconY(EStat::MANA));

	if(showLeadership)
		statIcons[static_cast<size_t>(EStat::LEADERSHIP)] = std::make_shared<CAnimImage>(
			AnimationPath::builtin("NH_creature_leadership_20"), 0,
			Rect(116, statIconY(EStat::LEADERSHIP), 20, 20));

	if(showRank)
		statIcons[static_cast<size_t>(EStat::RANK)] = std::make_shared<CAnimImage>(
			AnimationPath::builtin("NH_creature_rank_20"), 0,
			Rect(116, statIconY(EStat::RANK), 20, 20));
}

void CStackWindow::MainSection::addUnitStats(const CCreature & creature, const CStackInstance & armyStack,
	const CStack * battleStack, int damageMultiplier)
{
	if(battleStack != nullptr) // in battle
	{
		addAttackReadout(creature, *battleStack, battleStack->isShooter());
		addDefenseReadout(creature, *battleStack, battleStack->isShooter());
		addDamageReadout(armyStack.getMinDamage(battleStack->isShooter()) * damageMultiplier,
			battleStack->getMaxDamage(battleStack->isShooter()) * damageMultiplier, *battleStack);
		addStatLabel(EStat::HEALTH, creature.getMaxHealth(), battleStack->getMaxHealth());
		addStatLabel(EStat::SPEED, creature.getMovementRange(), battleStack->getMovementRange());
		if(showNewHorizonsStats)
			addStatLabel(EStat::INITIATIVE, creature.getBaseInitiative(), battleStack->getInitiative());

		if(battleStack->isShooter())
			addStatLabel(EStat::SHOTS, showNewHorizonsStats
				? creatureSupplementalStats::remainingOfTotal(battleStack->shots.available(), battleStack->shots.total())
				: std::to_string(battleStack->shots.total()) + " (" + std::to_string(battleStack->shots.available()) + ")");
		if(showNewHorizonsStats)
		{
			const auto * battleInfo = battleStack->getBattle();
			const auto liveBattle = battleInfo && GAME->interface() && GAME->interface()->cb
				? GAME->interface()->cb->getBattle(battleInfo->getBattleID()) : nullptr;
			addRangeReadout(liveBattle ? liveBattle->battleShootingRange(battleStack)
				: battle::shootingRange(*battleStack, battleStack->isShooter()));
		}
		if(battleStack->isCaster() && showsCasts(*battleStack))
			addStatLabel(EStat::MANA, showNewHorizonsStats
				? creatureSupplementalStats::remainingOfTotal(battleStack->casts.available(), battleStack->casts.total())
				: std::to_string(battleStack->casts.total()) + " (" + std::to_string(battleStack->casts.available()) + ")");
		addStatLabel(EStat::HEALTH_LEFT, battleStack->getFirstHPleft());

		const auto * battleInfo = battleStack->getBattle();
		auto battleCallback = battleInfo && GAME->interface() && GAME->interface()->cb
			? GAME->interface()->cb->getBattle(battleInfo->getBattleID())
			: nullptr;
		if(battleCallback && battleCallback->getBattle()
			&& newHorizonsMagic::rulesActive(battleCallback->getBattle()->getMagicRules()))
		{
			morale->set(battleStack, battleCallback.get());
			luck->set(battleStack, battleCallback.get());
		}
		else
		{
			morale->set(battleStack);
			luck->set(battleStack);
		}
	}
	else
	{
		const bool shooter = armyStack.hasBonusOfType(BonusType::SHOOTER) && armyStack.valOfBonuses(BonusType::SHOTS);
		const bool caster = showsCasts(armyStack);

		addAttackReadout(creature, armyStack, shooter);
		addDefenseReadout(creature, armyStack, shooter);
		addStatLabel(EStat::DAMAGE, armyStack.getMinDamage(shooter), armyStack.getMaxDamage(shooter));
		addStatLabel(EStat::HEALTH, creature.getMaxHealth(), armyStack.getMaxHealth());
		addStatLabel(EStat::SPEED, creature.getMovementRange(), armyStack.getMovementRange());
		if(showNewHorizonsStats)
			addStatLabel(EStat::INITIATIVE, creature.getBaseInitiative(), armyStack.getInitiative());

		if(shooter)
			addStatLabel(EStat::SHOTS, armyStack.valOfBonuses(BonusType::SHOTS));
		if(showNewHorizonsStats)
			addRangeReadout(battle::shootingRange(armyStack, shooter));
		if(caster)
			addStatLabel(EStat::MANA, armyStack.valOfBonuses(BonusType::CASTS));

		morale->set(&armyStack);
		luck->set(&armyStack);
	}

}

void CStackWindow::MainSection::addSupplementalStats(const CStackInstance & armyStack,
	const CStack * battleStack, const CGHeroInstance * hero)
{
	const auto readout = creatureSupplementalStats::query(armyStack, battleStack, hero, statMagicRules(battleStack, hero));
	addStatLabel(EStat::RETALIATIONS, readout.retaliations.unlimited
		? LIBRARY->generaltexth->translate("new-horizons.creature.stat.retaliations.unlimited")
		: creatureSupplementalStats::retaliationText(readout.retaliations));
	if(resistanceRules && readout.resistanceBasisPoints)
	{
		supplementalAreas[0] = std::make_shared<LRClickableAreaWText>(
			Rect(114, 30 + static_cast<int>(statRow(EStat::RETALIATIONS)) * creatureStatLayout::ROW_HEIGHT, 194, 20),
			statNames[static_cast<size_t>(EStat::RETALIATIONS)],
			LIBRARY->generaltexth->translate("new-horizons.creature.stat.retaliations.help"));
		for(size_t i = 0; i < resistanceRows.size(); ++i)
		{
			const auto & [stat, textId] = resistanceRows[i];
			addStatLabel(stat, creatureSupplementalStats::percentageText((*readout.resistanceBasisPoints)[i]));
			supplementalAreas[i + 1] = std::make_shared<LRClickableAreaWText>(
				Rect(114, 30 + static_cast<int>(statRow(stat)) * creatureStatLayout::ROW_HEIGHT, 194, 20),
				statNames[static_cast<size_t>(stat)], LIBRARY->generaltexth->translate(std::string(textId) + ".help"));
		}
		return;
	}
	addStatLabel(EStat::PHYSICAL_PROTECTION, readout.physicalReductionBasisPoints
		? creatureSupplementalStats::percentageText(*readout.physicalReductionBasisPoints) : "--");
	addStatLabel(EStat::MAGICAL_PROTECTION, creatureSupplementalStats::magicalProtectionText(readout));
	addStatLabel(EStat::MAGICAL_RESISTANCE,
		creatureSupplementalStats::percentageText(readout.magicResistancePercent * 100));

	const std::array<std::pair<EStat, const char *>, 4> help{{
		{EStat::RETALIATIONS, "new-horizons.creature.stat.retaliations.help"},
		{EStat::PHYSICAL_PROTECTION, "new-horizons.creature.stat.physicalProtection.help"},
		{EStat::MAGICAL_PROTECTION, "new-horizons.creature.stat.magicalProtection.help"},
		{EStat::MAGICAL_RESISTANCE, "new-horizons.creature.stat.magicalResistance.help"}
	}};
	for(size_t i = 0; i < help.size(); ++i)
	{
		auto text = LIBRARY->generaltexth->translate(help[i].second);
		if(help[i].first == EStat::MAGICAL_PROTECTION && creatureSupplementalStats::hasSpellOnlyMagicalProtection(readout))
		{
			// "*" marks protection that spells and abilities meet but ordinary magical attacks do not.
			MetaString split = MetaString::createFromTextID("new-horizons.creature.stat.magicalProtection.spellOnly");
			split.replaceRawString(creatureSupplementalStats::percentageText(*readout.spellMagicalReductionBasisPoints));
			split.replaceRawString(creatureSupplementalStats::percentageText(*readout.magicalReductionBasisPoints));
			text = split.toString(&GAME->translator()) + "\n\n" + text;
		}
		supplementalAreas[i] = std::make_shared<LRClickableAreaWText>(
			Rect(114, 30 + static_cast<int>(statRow(help[i].first)) * creatureStatLayout::ROW_HEIGHT, 194, 20),
			statNames[static_cast<size_t>(help[i].first)], text);
	}
}
