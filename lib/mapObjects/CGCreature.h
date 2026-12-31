/*
 * CGCreature.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "army/CArmedInstance.h"
#include "../ResourceSet.h"
#include "../entities/hero/NewHorizonsDiplomacy.h"

#include <stdexcept>

class DLL_LINKAGE CGCreature : public CArmedInstance //creatures on map
{
public:
	using CArmedInstance::CArmedInstance;

	enum Action {
		FIGHT = -2, FLEE = -1, JOIN_FOR_FREE = 0 //values > 0 mean gold price
	};

	enum class Character : int8_t {
		COMPLIANT = 0,
		FRIENDLY = 1,
		AGGRESSIVE = 2,
		HOSTILE = 3,
		SAVAGE = 4,
		CUSTOM = 5
	};

	enum class UpgradedStackPresence : int8_t {
		RANDOM = -1,
		NEVER = 0,
		ALWAYS = 1
	};

	Character initialCharacter = Character::COMPLIANT;
	int8_t agression = 0; // h3 range: -4 -> compliant, 10 -> savage, set on init
	MetaString message; //message printed for attacking hero
	TResources resources; // resources given to hero that has won with monsters
	ArtifactID gainedArtifact; //ID of artifact gained to hero, -1 if none
	bool neverFlees = false; //if true, the troops will never flee
	bool notGrowingTeam = false; //if true, number of units won't grow
	int64_t temppower = 0; //used to handle fractional stack growth for tiny stacks
	int64_t stacksCount = -1; // the split stack count specified in a HotA 1.7 map (0 - one more, -1 - default, -2 one less, -3 average)
	UpgradedStackPresence upgradedStackPresence = UpgradedStackPresence::RANDOM;
	int8_t joiningPercentage = -1;
	bool joinOnlyForMoney = false;
	/// Explicit map-authored opt-out from New Horizons deterministic Diplomacy.
	bool diplomacyEligible = true;

	bool refusedJoining = false;

	/// Players who saw the exact numbers in the question before a fight. The adventure
	/// map shows them this army's current numbers instead of an approximate word.
	std::set<PlayerColor> inspectedBy;

	void onHeroVisit(IGameEventCallback & gameEvents, const CGHeroInstance * h) const override;
	MetaString getHoverText(PlayerColor player) const override;
	MetaString getHoverText(const CGHeroInstance * hero) const override;
	MetaString getPopupText(PlayerColor player) const override;
	MetaString getPopupText(const CGHeroInstance * hero) const override;
	std::vector<Component> getPopupComponents(PlayerColor player) const override;
	void initObj(IGameRandomizer & gameRandomizer) override;
	void pickRandomObject(IGameRandomizer & gameRandomizer) override;
	void newTurn(IGameEventCallback & gameEvents, IGameRandomizer & gameRandomizer) const override;
	void battleFinished(IGameEventCallback & gameEvents, const CGHeroInstance *hero, const BattleResult &result) const override;
	void blockingDialogAnswered(IGameEventCallback & gameEvents, const CGHeroInstance *hero, int32_t answer) const override;
	void onSuccessfulNewHorizonsRecruitment(IGameEventCallback & gameEvents, const CGHeroInstance & hero) const;
	CreatureID getCreatureID() const;
	const CCreature * getCreature() const;
	TQuantity getJoiningAmount() const;
	newHorizonsDiplomacy::Forecast getNewHorizonsDiplomacyForecast(const CGHeroInstance & hero) const;
	using CGObjectInstance::passableFor;
	bool passableFor(const CGHeroInstance * hero) const override;

	//stack formation depends on position,
	bool containsUpgradedStack() const;
	int getNumberOfStacks(const CGHeroInstance *hero) const;

	/// How this army splits up for a fight. Which upgrade the upgraded stack becomes
	/// is only decided when the fight starts.
	struct BattleFormation
	{
		std::vector<TQuantity> stacks; ///< creature count per slot
		std::optional<size_t> upgradedStack; ///< slot of the stack that fights upgraded
	};
	BattleFormation getBattleFormation(const CGHeroInstance * hero) const;

	/// The army's current numbers, such as "343 Pikemen, 57 Halberdiers". Without a hero
	/// the split is unknown, so an upgraded stack is not told apart.
	MetaString getExactQuantityText(const CGHeroInstance * hero) const;
	/// How dangerous this army is for the hero, as the map tooltip and the window before a fight say it.
	MetaString getThreatText(const CGHeroInstance & hero) const;

	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving && !diplomacyEligible
			&& !h.hasFeature(Handler::Version::NEW_HORIZONS_DIPLOMACY_ELIGIBILITY))
			throw std::runtime_error("Cannot write New Horizons Diplomacy eligibility to an older format");
		if(h.saving && !inspectedBy.empty()
			&& !h.hasFeature(Handler::Version::NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES))
			throw std::runtime_error("Cannot write neutral army inspections to an older format");
		h & static_cast<CArmedInstance&>(*this);
		if(h.version >= Handler::Version::HOTA_MAP_FORMAT_EXTENSIONS_2)
		{
			h & initialCharacter;
		}
		else
		{
			int32_t identifier = 0;
			h & identifier;
		}
		h & agression;
		h & message;
		h & resources;
		h & gainedArtifact;
		h & neverFlees;
		h & notGrowingTeam;
		h & temppower;
		h & refusedJoining;
		h & formation;
		if(h.version >= Handler::Version::HOTA_MAP_STACK_COUNT)
			h & stacksCount;

		if(h.version >= Handler::Version::HOTA_MAP_FORMAT_EXTENSIONS_2)
			h & joiningPercentage;

		if(h.version >= Handler::Version::HOTA_MAP_FORMAT_EXTENSIONS)
		{
			h & upgradedStackPresence;
			h & joinOnlyForMoney;
		}
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_DIPLOMACY_ELIGIBILITY))
			h & diplomacyEligible;
		else if(!h.saving)
			diplomacyEligible = true;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES))
			h & inspectedBy;
		else if(!h.saving)
			inspectedBy.clear();
	}
protected:
	void setPropertyDer(ObjProperty what, ObjPropertyID identifier) override;
	void serializeJsonOptions(JsonSerializeFormat & handler) override;

private:
	void fight(IGameEventCallback & gameEvents, const CGHeroInstance * h) const;
	void flee(IGameEventCallback & gameEvents, const CGHeroInstance * h) const;
	void fleeDecision(IGameEventCallback & gameEvents, const CGHeroInstance * h, ui32 pursue) const;
	void joinDecision(IGameEventCallback & gameEvents, const CGHeroInstance * h, int cost, ui32 accept) const;

	int takenAction(const CGHeroInstance *h, bool allowJoin=true) const; //action on confrontation: -2 - fight, -1 - flee, >=0 - will join for given value of gold (may be 0)
	void giveReward(IGameEventCallback & gameEvents, const CGHeroInstance * h) const;
	MetaString getMonsterLevelText() const;
	MetaString getApproximateQuantityText() const;
	MetaString getQuantityText(PlayerColor player, const CGHeroInstance * hero, bool showInspected) const;
	int getDefaultNumberOfStacks(const CGHeroInstance * hero) const;
	int getNumberOfStacksFromBonus(const CGHeroInstance * hero) const;
	ui32 hashByPosition() const;
};
