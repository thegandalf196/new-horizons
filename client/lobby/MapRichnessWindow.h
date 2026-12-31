/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../windows/CWindowObject.h"
#include "../../lib/rmg/MapRichness.h"

class CButton;
class CLabel;
class CToggleGroup;
class LRClickableAreaWText;
class FilledTexturePlayerColored;

/// How rich a random map is: one row for each option of rmg::MapRichness, its levels side by side without gaps.
/// The choices reach the lobby with OK only.
class MapRichnessWindow final : public CWindowObject
{
	using Accept = std::function<void(const rmg::MapRichness &)>;

	rmg::MapRichness chosen;
	std::shared_ptr<FilledTexturePlayerColored> backgroundTexture;
	std::vector<std::shared_ptr<CLabel>> labels;
	std::vector<std::shared_ptr<LRClickableAreaWText>> helps;
	std::map<rmg::RichnessOption, std::shared_ptr<CToggleGroup>> groups;
	std::shared_ptr<CButton> buttonDefault;
	std::shared_ptr<CButton> buttonOk;
	std::shared_ptr<CButton> buttonCancel;

	void addRow(const rmg::MapRichness::Row & row, const rmg::RichnessRules & rules, int y);
	void select(const rmg::MapRichness & richness);

public:
	/// `usual` is what the Default button brings back. Levels that `rules` do not allow cannot be chosen.
	MapRichnessWindow(const rmg::MapRichness & current, const rmg::MapRichness & usual, const rmg::RichnessRules & rules, Accept accept);
};
