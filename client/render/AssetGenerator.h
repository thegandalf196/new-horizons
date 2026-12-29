/*
 * AssetGenerator.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "ImageLocator.h"
#include "../../lib/Rect.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace scenarioCardLayout
{
struct Strip;
}
class PlayerColor;

class ISharedImage;
class CanvasImage;
class IImage;
namespace supportTentArt { struct Pixels; }

class AssetGenerator
{
public:
	/// Read a loaded image back as plain RGBA pixels (load-time composition only).
	static supportTentArt::Pixels readPixels(const std::shared_ptr<IImage> & image);
	using AnimationLayoutMap = std::map<size_t, std::vector<ImageLocator>>;
	using CanvasPtr = std::shared_ptr<CanvasImage>;
	using ImageGenerationFunctor = std::function<CanvasPtr()>;

	void initialize();

	std::shared_ptr<ISharedImage> generateImage(const ImagePath & image);
	bool preferGeneratedImage(const ImagePath & image) const;

	std::map<ImagePath, std::shared_ptr<ISharedImage>> generateAllImages();
	std::map<AnimationPath, AnimationLayoutMap> generateAllAnimations();

	bool hasAnimationFile(const AnimationPath & path) const;
	void addImageFile(const ImagePath & path, ImageGenerationFunctor & img);
	void addAnimationFile(const AnimationPath & path, AnimationLayoutMap & anim);
	void addBackpackBackground(const std::string & fileName, const Point & size);
	void addDialogBackground(const std::string & fileName, const Point & size);
	void addSpellResearchBackground(const std::string & fileName, const Point & size);
	void addRecruitmentBackground(const std::string & fileName, const Point & size);
	void addUniversityBackground(const std::string & fileName, const Point & size, int skillColumns);
	void addUniversityConfirmBackground(const std::string & fileName, const Point & size, int costElements);

	AnimationLayoutMap createAdventureMapButton(const ImagePath & overlay, bool small);
	AnimationLayoutMap createSliderBar(bool brown, bool horizontal, int length);
	AnimationLayoutMap createAdventureOptionsButton(const ImagePath & overlay);

private:
	struct MenuTitleArtReplacement
	{
		std::string resource;
		std::uint32_t crc32 = 0;
		std::string image;
		int x = 0;
		int y = 0;
	};

	struct PaletteAnimation
	{
		/// index of first color to cycle
		int32_t start;
		/// total numbers of colors to cycle
		int32_t length;
	};

	std::map<ImagePath, ImageGenerationFunctor> imageFiles;
	std::map<AnimationPath, AnimationLayoutMap> animationFiles;
	mutable std::mutex menuTitleArtMutex;
	mutable bool menuTitleArtMetadataLoaded = false;
	mutable std::vector<MenuTitleArtReplacement> menuTitleArtReplacements;
	mutable std::map<std::string, std::optional<ResourcePath>> menuTitleSourcePaths;
	mutable std::map<std::string, std::optional<std::uint32_t>> menuTitleSourceCrc32;

	CanvasPtr createPointBlankCursor(bool penalty) const;
	CanvasPtr createNewHorizonsMenuTitleImage(const std::string & resource) const;
	CanvasPtr createAcademyTownIconBuiltToday(
		const std::string & normalImage,
		const AnimationPath & originalAnimation,
		size_t normalFrame,
		size_t builtFrame) const;
	CanvasPtr createAcademyCreaturePortrait(
		size_t originalFrame,
		const std::string & maskImage,
		const std::string & sourceAnimation = "TWCRPORT",
		int sourceFrame = -1) const;
	CanvasPtr createCreatureFramePortrait(
		const AnimationPath & originalAnimation,
		size_t group,
		size_t frame,
		const ImagePath & backdrop,
		const Point & size,
		int inset) const;
	CanvasPtr createCreatureImagePortrait(
		const ImagePath & sourceImage,
		const Rect & sourceCrop,
		const ImagePath & backdrop,
		const Point & size,
		int inset) const;
	CanvasPtr composeCreaturePortrait(
		const ImageLocator & bodyLocator,
		const ImagePath & backdrop,
		const Point & size,
		int inset,
		const std::optional<Rect> & sourceCrop = std::nullopt,
		bool opaqueBodyOnly = false) const;
	CanvasPtr createAcademyMapLayer(
		const AnimationPath & originalAnimation,
		size_t frame,
		EImageBlitMode layer) const;
	void loadMenuTitleArtMetadata() const;
	std::optional<ResourcePath> resolveMenuTitleSourcePath(const std::string & resource) const;
	std::optional<std::uint32_t> getMenuTitleSourceCrc32(const ResourcePath & sourcePath) const;
	CanvasPtr createAdventureOptionsCleanBackground() const;
	CanvasPtr createBigSpellBook() const;
	CanvasPtr createPlayerColoredBackground(const PlayerColor & player) const;
	CanvasPtr createCombatUnitNumberWindow(float multR, float multG, float multB) const;
	CanvasPtr createCampaignBackground(int selection) const;
	CanvasPtr createSpellTabNone() const;
	CanvasPtr createResBarElement(const PlayerColor & player) const;
	CanvasPtr createChroniclesCampaignImages(int chronicle) const;
	CanvasPtr createPaletteShiftedImage(const AnimationPath & source, const std::vector<PaletteAnimation> & animation, int frameIndex, int paletteShiftCounter) const;
	CanvasPtr createAdventureMapButtonClear(const PlayerColor & player, bool small) const;
	void registerAcademyTownIcons();
	/// The flight of arrows of the stance Volley, from the arrow of the installed game.
	void registerVolleyEffect();
	CanvasPtr createVolleyFrame(int frame) const;
	void registerAcademyCreaturePortraits();
	void registerAcademyMapLayers();
	void registerWindowAssets();
	void registerDialogAssets();
	void registerLobbyAssets();
	void registerCreaturePanelAssets();
	void registerSupportTentAssets();
	CanvasPtr createOriginalDefFrameImage(const AnimationPath & animation, int group, int frame) const;
	CanvasPtr createSupportTentFrame(const std::string & faction, int group, int frame) const;
	CanvasPtr copyPixels(const supportTentArt::Pixels & pixels) const;
	CanvasPtr copyImage(const std::shared_ptr<IImage> & image) const;
	CanvasPtr createSupportTentPortrait(const std::string & faction) const;
	CanvasPtr createSupportTentIcon(const std::string & faction, bool small) const;
	CanvasPtr createCreatureInfoPanel(int boxesAmount, bool showNewHorizonsStats = false, bool showRank = false,
		bool showLeadership = true, int extraRows = 0) const;
	CanvasPtr createCreatureInitiativeIcon() const;
	enum class CreatureStatGlyph { RETALIATIONS, PHYSICAL_RESISTANCE, MAGICAL_RESISTANCE };
	CanvasPtr createCreatureStatIcon(CreatureStatGlyph glyph) const;
	CanvasPtr createBackpackDialogBackground(const Point & size) const;
	CanvasPtr createDialogBackground(const Point & size, bool withStatusBar = false) const;
	CanvasPtr createSplitDialogBackground(PlayerColor color) const;
	CanvasPtr createNewHorizonsHeroBackground(bool leadership = true) const;
	/// Exchange window background, see client/windows/ExchangeWindowLayout.h.
	CanvasPtr createNewHorizonsExchangeBackground(bool leadership) const;
	CanvasPtr createOrdersBattleBar(const PlayerColor & player) const;
	CanvasPtr createNewHorizonsLevelUpBackground() const;
	CanvasPtr createStackExperienceDialogBackground(const Point & size, int rowCount) const;
	CanvasPtr createRecruitmentDialogBackground(const Point & size) const;
	CanvasPtr createUniversityDialogBackground(const Point & size, int skillColumns) const;
	CanvasPtr createUniversityConfirmDialogBackground(const Point & size, int costElements) const;
	enum CreateResourceWindowType{ ARTIFACTS_BUYING, ARTIFACTS_SELLING, MARKET_RESOURCES, FREELANCERS_GUILD, TRANSFER_RESOURCES };
	CanvasPtr createResourceWindow(CreateResourceWindowType type, int count, PlayerColor color) const;
	enum CreatureInfoPanelElement{ BONUS_EFFECTS, SPELL_EFFECTS, LEADERSHIP, BUTTON_PANEL, COMMANDER_BACKGROUND, COMMANDER_ABILITIES };
	CanvasPtr createCreatureInfoPanelElement(CreatureInfoPanelElement element) const;
	CanvasPtr createQuestWindow() const;
	AnimationLayoutMap createGSPButtonClear();
	AnimationLayoutMap createGSPButton2Arrow();
	CanvasPtr createScenarioCardBoxes(std::span<const scenarioCardLayout::Strip> strips) const;
	CanvasPtr createPlayersBackground() const;
	AnimationLayoutMap createWidenedLobbyButton(const std::string & source, const std::string & name, int width);
	AnimationLayoutMap createNewHorizonsOrdersButton();
	/// Framed 48x30 transfer button: `arrows` -1 points left, 1 right, 2 both ways.
	AnimationLayoutMap createExchangeTransferButton(int arrows);
	CanvasPtr createGateListColored(PlayerColor color, PlayerColor backColor) const;
	CanvasPtr createHeroSlotsColored(PlayerColor backColor) const;
	CanvasPtr createStackArtifactIndicator(const Point & size) const;
	CanvasPtr createMuPopUpCustom() const;
	CanvasPtr createStackExperienceIcon(const std::string & iconId) const;
	CanvasPtr createStackExperienceInactiveOverlay() const;
	CanvasPtr createAdventureOptionsBackground(PlayerColor color) const;
	CanvasPtr createDeadCommanderOverlay() const;

	void createPaletteShiftedSprites();
	void generatePaletteShiftedAnimation(const AnimationPath & source, const std::vector<PaletteAnimation> & animation);
};
