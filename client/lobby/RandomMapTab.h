/*
 * RandomMapTab.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CSelectionBase.h"

#include "../../lib/FunctionList.h"
#include "../../lib/GameConstants.h"
#include "../../lib/rmg/CRmgTemplate.h"
#include "../../lib/rmg/MapRichness.h"
#include "../gui/InterfaceObjectConfigurable.h"

#include <optional>

class CMapGenOptions;

class CToggleButton;
class CLabel;
class CLabelGroup;
class CSlider;
class CPicture;
class CTextInput;
class TransparentFilledRectangle;

class RandomMapTab : public InterfaceObjectConfigurable
{
public:
	RandomMapTab();

	void updateMapInfoByHost();
	void setMapGenOptions(std::shared_ptr<CMapGenOptions> opts);
	void setTemplate(const CRmgTemplate *);

	void saveOptions(const CMapGenOptions & options);
	void loadOptions();
	CMapGenOptions & obtainMapGenOptions() {return *mapGenOptions;}
	bool isCustomMapSizeMode() const { return customMapSizeMode; }
	size_t getCustomMapSizeIconFrame() const;

	CFunctionList<void(std::shared_ptr<CMapInfo>, std::shared_ptr<CMapGenOptions>)> mapInfoChanged;

private:
	void initializeTemplateSelector();
	void updateTemplateSelection();
	/// The templates this lobby lets the player choose, by name.
	std::vector<const CRmgTemplate *> offeredTemplates() const;
	void setSealedLands(bool on);
	void showSealedLands();
	void openRichness();
	/// What this page starts with.
	rmg::MapRichness usualRichness() const;
	/// Two sides, whatever the options were before.
	void applyTournamentPlayers();
	void applyTournamentDefaults();
	std::string storageKey() const;
	void deactivateButtonsFrom(CToggleGroup & group, const std::set<int> & allowed);
	std::vector<int> getStandardMapSizes() const;
	std::optional<int> getMapSizeForButtonId(int btnId) const;
	bool isCustomSizeButtonId(int btnId) const;
	void onToggleMapSize(int btnId);

	/// Opened from Tournament in the main menu: a smaller page, and maps without contact between the sides.
	const bool tournament;

	std::shared_ptr<CMapInfo> mapInfo;
	std::shared_ptr<CMapGenOptions> mapGenOptions;
	
	//options allowed - need to store as impact each other
	std::set<int> playerCountAllowed;
	std::set<int> playerTeamsAllowed;
	std::set<int> compCountAllowed;
	std::set<int> compTeamsAllowed;
	bool customMapSizeMode = false;

	int templateIndex;
};

class TeamAlignmentsWidget: public InterfaceObjectConfigurable
{
public:
	TeamAlignmentsWidget(RandomMapTab & randomMapTab);
	
private:
	void checkTeamCount();

	std::shared_ptr<CFilledTexture> background;
	std::shared_ptr<CLabelGroup> labels;
	std::shared_ptr<CButton> buttonOk;
	std::shared_ptr<CButton> buttonCancel;
	std::vector<std::shared_ptr<CToggleGroup>> players;
	std::vector<std::shared_ptr<CIntObject>> placeholders;
};

class TeamAlignments: public CWindowObject
{
	std::shared_ptr<TeamAlignmentsWidget> widget;
public:
	TeamAlignments(RandomMapTab & randomMapTab);
};

class RandomMapTab;

class SetSizeWindow: public CWindowObject
{
	std::shared_ptr<FilledTexturePlayerColored> background;
	std::vector<std::shared_ptr<CLabel>> titles;
	std::shared_ptr<CButton> buttonOk;
	std::shared_ptr<CButton> buttonCancel;
	std::shared_ptr<CButton> buttonMapLayers;
	std::vector<std::shared_ptr<CLabel>> sizeLabels;

	std::vector<std::shared_ptr<CTextInput>> numInputs;
	std::vector<std::shared_ptr<TransparentFilledRectangle>> rectangles;
public:
	SetSizeWindow(RandomMapTab & randomMapTab, int3 initSize, const CRmgTemplate * mapTemplate, std::function<void(int3)> cb);
};

class MapLayerSelection : public CWindowObject
{
	std::shared_ptr<CButton> buttonOk;
	std::shared_ptr<CButton> buttonCancel;
	std::shared_ptr<FilledTexturePlayerColored> background;
	std::vector<std::shared_ptr<CLabel>> titles;
	std::vector<std::shared_ptr<CLabel>> levelLabels;
	std::vector<std::shared_ptr<CLabel>> layerLabels;
	std::vector<std::shared_ptr<CButton>> prevButtons;
	std::vector<std::shared_ptr<CButton>> nextButtons;
	std::vector<MapLayerId> selectedLayers;
public:
	MapLayerSelection(RandomMapTab & randomMapTab, int initialLevels);
};
