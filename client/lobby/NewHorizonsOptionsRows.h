/*
 * NewHorizonsOptionsRows.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"

#include <functional>
#include <string>
#include <vector>

class CLabel;
class CMultiLineLabel;
class CSlider;
class CToggleButton;
struct ExtraOptionsInfo;
struct StartInfo;

/// One row of the NH Options tab. Rows stack vertically in the order the tab
/// adds them; each reads its value from the lobby StartInfo in refresh() and
/// submits changes through NewHorizonsOptionsRow::submit().
class NewHorizonsOptionsRow : public CIntObject
{
public:
	static constexpr int LEFT = 70;
	static constexpr int WIDTH = 308;

	explicit NewHorizonsOptionsRow(Point origin);
	/// Vertical space this row occupies, including its spacing below.
	virtual int height() const = 0;
	/// Show the current lobby value; `editable` is false for saved games,
	/// guests and the in-game scenario information.
	virtual void refresh(const StartInfo & start, bool editable) = 0;

	/// True only for the host of a fresh new game, whatever its mode (not loads).
	static bool hostsNewGame();
	/// The same without Battle, which shows no match rules to change.
	static bool canChangeStartOptions();
	/// Copy the lobby's ExtraOptionsInfo, apply `change`, send it to the host.
	static void submit(const std::function<void(ExtraOptionsInfo &)> & change);
};

/// Yellow title, value text on the right, a native blue slider and tiny help text.
/// A right-click anywhere on the row can show a longer explanation.
class NewHorizonsSliderRow final : public NewHorizonsOptionsRow
{
public:
	struct Definition
	{
		std::string titleTextId;
		int positions = 2;
		int helpHeight = 40;
		std::function<int(const StartInfo &)> position;
		std::function<void(ExtraOptionsInfo &, int)> apply;
		std::function<std::string(const StartInfo &, int)> valueText;
		std::function<std::string(const StartInfo &, int, bool editable)> helpText;
		std::string popupTextId; ///< optional: the longer explanation
	};

	NewHorizonsSliderRow(Point origin, Definition definition);
	int height() const override;
	void refresh(const StartInfo & start, bool editable) override;
	void showPopupWindow(const Point & cursorPosition) override;

private:
	Definition definition;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<CLabel> value;
	std::shared_ptr<CSlider> slider;
	std::shared_ptr<CMultiLineLabel> help;
};

/// Native checkbox with a yellow title and tiny help text, for on/off match rules.
class NewHorizonsToggleRow final : public NewHorizonsOptionsRow
{
public:
	struct Definition
	{
		std::string titleTextId;
		std::string helpTextId;
		int helpHeight = 28;
		int width = WIDTH;
		int boxY = 0; ///< moves the checkbox down beside its texts
		std::function<bool(const StartInfo &)> enabled;
		/// Optional: another rule decides this one, so it cannot be changed.
		std::function<bool(const StartInfo &)> locked;
		std::function<void(ExtraOptionsInfo &, bool)> apply;
		/// For a checkbox that is not a match rule: called instead of submitting `apply`.
		std::function<void(bool)> toggled;
	};

	NewHorizonsToggleRow(Point origin, Definition definition);
	int height() const override;
	void refresh(const StartInfo & start, bool editable) override;

private:
	Definition definition;
	std::shared_ptr<CToggleButton> toggle;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<CMultiLineLabel> help;
};
