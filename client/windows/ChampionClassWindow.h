/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CWindowObject.h"
#include "CommandEnhancementDialogState.h"
#include "HeroChoiceWindow.h"

class CButton;
class CGHeroInstance;
class CLabel;
class ChampionClassCard;

/// Asks a hero's player for one of the two champion classes. It stays open until the choice is made.
class ChampionClassWindow : public CWindowObject, public IHeroChoiceWindow
{
	QueryID choice;
	CommandEnhancementDialogState state;
	std::function<int(int)> submit;
	std::vector<std::shared_ptr<CIntObject>> elements;
	std::array<std::shared_ptr<ChampionClassCard>, 2> cards;
	std::shared_ptr<CButton> confirm;

	void select(int index);
	void confirmSelection();
	void refresh();

public:
	/// The callback sends the index of the class and returns the number of the request.
	ChampionClassWindow(const CGHeroInstance & hero, QueryID choice, std::function<int(int)> submit);

	void requestApplied(uint32_t requestID, bool success);
	void queryResolved(QueryID query);
	void keyPressed(EShortcut key) override;
	QueryID choiceID() const override { return choice; }
	void withdraw() override { CWindowObject::close(); }
	void close() override;
};
