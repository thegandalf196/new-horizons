/*
 * StackInfoBasicPanel.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "BattleSidePanel.h"
#include "NewHorizonsBattleStatus.h"
#include "ArcaneInspirationPresentation.h"
#include "ElementalAttunementPresentation.h"
#include "../../lib/battle/UnitShieldState.h"

#include <cstdint>
#include <array>
#include <optional>
#include <string>
#include <vector>

class CStack;
class CPlayerBattleCallback;

class CLabel;
class CMultiLineLabel;
class CAnimImage;
class CPicture;
class LRClickableAreaWText;

class StackInfoBasicPanel : public BattleSidePanel
{
private:
	std::shared_ptr<CPicture> background;
	std::shared_ptr<CPicture> background2;
	std::vector<std::shared_ptr<CLabel>> labels;
	std::vector<std::shared_ptr<CMultiLineLabel>> labelsMultiline;
	std::vector<std::shared_ptr<CAnimImage>> icons;
	std::vector<std::shared_ptr<CPicture>> temporaryCreatureIcons;
	std::vector<std::shared_ptr<CIntObject>> physicalStatusIcons;
	std::vector<std::shared_ptr<LRClickableAreaWText>> statusTooltips;
	std::shared_ptr<CPlayerBattleCallback> battleCallback;
	newHorizonsBattleStatus::StackInfoStatusSnapshot displayedStatus;
	int displayedFocusCharges = 0;
	battle::ShieldSnapshot displayedShields;
	std::optional<battle::ShieldSnapshot> shieldPresentationOverride;
	void appendVitalStatus(const CStack * stack);
	newHorizonsBattleStatus::BattleMoraleReadback displayedMoraleReadback;
	newHorizonsBattleStatus::BattleLuckReadback displayedLuckReadback;
	std::string displayedSoulChainSignature;
	arcaneInspirationPresentation::Readout displayedInspiration;
	elementalAttunementPresentation::Readout displayedAttunement;
	int displayedMorale = 0;
	int32_t displayedSummonRounds = 0;
	std::optional<newHorizonsBattleStatus::BattleBonusDescriptionCacheKey> bonusDescriptionCacheKey;
	std::vector<std::string> cachedLuckBonusDescriptions;
	std::vector<std::string> cachedMoraleBonusDescriptions;
	void refreshBonusDescriptionCache(const CStack * stack);
	void appendActionStatus();

	static inline const Rect PORTRAIT{10, 6, 58, 64};
	static constexpr int BADGE_HEIGHT = 11;
	int badgeCount = 0;
	/// Adds one short yellow status word over the top of the portrait, below the badges already there.
	void appendBadge(const std::string & text, const std::string & tooltip);

public:
	StackInfoBasicPanel(
		const CStack * stack, std::shared_ptr<CPlayerBattleCallback> battleCallback, bool initializeBackground,
		std::optional<battle::ShieldSnapshot> shields = std::nullopt);

	void initializeData(const CStack * stack);
	void update(const CStack * updatedInfo);
	void refreshDefendStatus(const CStack * updatedInfo,
		std::optional<battle::ShieldSnapshot> shields = std::nullopt);
	bool containsPoint(const Point & point) const;
};
