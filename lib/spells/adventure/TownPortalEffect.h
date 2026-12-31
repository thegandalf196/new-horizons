/*
 * TownPortalEffect.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include "TownRelatedAdventureSpellEffect.h"

class CGTownInstance;
class CGHeroInstance;
class IGameInfoCallback;

class DLL_LINKAGE TownPortalEffect final : public spells::adventure::TownRelatedAdventureSpellEffect
{
	int movementPointsRequired;
	int movementPointsTaken;

public:
	TownPortalEffect(const CSpell * s, const JsonNode & config);

	/// Least Movement the hero must have left to cast the spell.
	int getMovementPointsRequired(const CGHeroInstance * hero) const;
	int getMovementPointsTaken(const CGHeroInstance * hero, int remainingMovement) const;
	bool usesNearestControlledTown(const CGHeroInstance * hero) const;
	bool townSelectionAllowed(const CGHeroInstance * hero = nullptr) const override;
	std::vector<const CGTownInstance *> getControlledTowns(const IGameInfoCallback & callback, const CGHeroInstance * hero) const;
	std::string getTargetingHintTextId(const spells::Caster * caster) const override;

private:
	std::vector<const CGTownInstance *> getPlayerTeamTowns(SpellCastEnvironment * env, const AdventureSpellCastParameters & parameters) const override;
	bool shouldOfferTownInDialog(const CGTownInstance * town) const override;
	void configureDialogTitleAndDescription(MetaString & title, MetaString & description) const override;
	ESpellCastResult beginCastExtraChecks(SpellCastEnvironment * env, const AdventureSpellCastParameters & parameters, const std::vector<const CGTownInstance *> & towns) const override;
	ESpellCastResult applyAdventureEffects(SpellCastEnvironment * env, const AdventureSpellCastParameters & parameters) const override;
	void endCast(SpellCastEnvironment * env, const AdventureSpellCastParameters & parameters) const override;
};
