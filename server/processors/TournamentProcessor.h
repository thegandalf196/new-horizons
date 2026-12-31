/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

class BattleInfo;
class CGameHandler;
class CGHeroInstance;
struct BattleResult;

/// Runs the scheduled fights of Tournament mode on the morning of their day, before anybody's turn:
/// announcement, battle, return to the state of that morning, result, and then the turns or the end of the match.
/// Nothing of it is saved: no game can be saved during a fight, and a due fight starts again after loading.
class TournamentProcessor : boost::noncopyable
{
	enum class Stage
	{
		IDLE,
		ANNOUNCED,
		FIGHTING,
		FOUGHT ///< waits until both sides have closed what the battle left open
	};

	CGameHandler & gameHandler;
	Stage stage = Stage::IDLE;

	const CGHeroInstance * heroOf(PlayerColor side) const;
	std::optional<PlayerColor> humanSide() const;
	void announce(PlayerColor player);
	void startFight();
	void reportResult() const;

public:
	explicit TournamentProcessor(CGameHandler & gameHandler);

	/// Called before the first turn of a day. True while a scheduled fight must come first.
	bool holdsTurns();
	/// The battle being set up is the scheduled fight.
	bool isFighting() const { return stage == Stage::FIGHTING; }
	/// Takes the place of all consequences of an ordinary battle.
	void finishFight(const BattleInfo & battle, const BattleResult & result);
	/// Goes on once neither side has anything left to answer.
	void onQueryStackChanged();
};
