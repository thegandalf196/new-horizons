/*
 * CAdventureMapWidget.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "AdventureMapWidget.h"

#include "AdventureMapShortcuts.h"
#include "../windows/BugReportWindow.h"
#include "CInfoBar.h"
#include "CList.h"
#include "CMinimap.h"
#include "CResDataBar.h"
#include "AdventureState.h"
#include "TournamentCounter.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../mapView/MapView.h"
#include "render/AssetGenerator.h"
#include "render/IImage.h"
#include "render/IRenderHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"

#include "../CPlayerInterface.h"
#include "../PlayerLocalState.h"

#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/constants/StringConstants.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/MapLayerHandler.h"

namespace
{
constexpr int legacyResourceBarWidth = 794;
constexpr int additionalResourceCellWidth = 84;

int additionalResourceReserve(int footerWidth)
{
	const int slots = std::max(0, (footerWidth - legacyResourceBarWidth) / additionalResourceCellWidth);
	const int resources = std::ranges::count_if(LIBRARY->resourceTypeHandler->getAllObjects(),
		[](GameResID resource) { return resource.getNum() >= GameConstants::RESOURCE_QUANTITY; });
	return std::min(slots, resources) * additionalResourceCellWidth;
}
}

AdventureMapWidget::AdventureMapWidget( std::shared_ptr<AdventureMapShortcuts> shortcuts )
	: shortcuts(shortcuts)
	, mapLevel(0)
{
	pos.x = pos.y = 0;
	pos.w = ENGINE->screenDimensions().x;
	pos.h = ENGINE->screenDimensions().y;

	REGISTER_BUILDER("adventureInfobar",            &AdventureMapWidget::buildInfobox             );
	REGISTER_BUILDER("adventureMapImage",           &AdventureMapWidget::buildMapImage            );
	REGISTER_BUILDER("adventureMapButton",          &AdventureMapWidget::buildMapButton           );
	REGISTER_BUILDER("adventureMapContainer",       &AdventureMapWidget::buildMapContainer        );
	REGISTER_BUILDER("adventureMapGameArea",        &AdventureMapWidget::buildMapGameArea         );
	REGISTER_BUILDER("adventureMapHeroList",        &AdventureMapWidget::buildMapHeroList         );
	REGISTER_BUILDER("adventureMapIcon",            &AdventureMapWidget::buildMapIcon             );
	REGISTER_BUILDER("adventureMapTownList",        &AdventureMapWidget::buildMapTownList         );
	REGISTER_BUILDER("adventureMinimap",            &AdventureMapWidget::buildMinimap             );
	REGISTER_BUILDER("adventureResourceDateBar",    &AdventureMapWidget::buildResourceDateBar     );
	REGISTER_BUILDER("adventureStatusBar",          &AdventureMapWidget::buildStatusBar           );
	REGISTER_BUILDER("adventurePlayerTexture",      &AdventureMapWidget::buildTexturePlayerColored);
	REGISTER_BUILDER("adventureResourceAdditional", &AdventureMapWidget::buildResourceAdditional  );
	REGISTER_BUILDER("adventureTournamentCounter",  &AdventureMapWidget::buildTournamentCounter   );

	addCallback("reportBug", [](int) { BugReportWindow::openSession(""); });

	for (const auto & entry : shortcuts->getShortcuts())
		addShortcut(entry.shortcut, entry.callback);

	const bool portraitLayout = pos.w < pos.h && settings["video"]["allowPortrait"].Bool();
	const JsonNode config(JsonPath::builtin(portraitLayout ? "config/widgets/adventureMapPortrait.json" : "config/widgets/adventureMap.json"));

	for(const auto & entry : config["options"]["imagesPlayerColored"].Vector())
		playerColoredImages.push_back(ImagePath::fromJson(entry));

	build(config);
	// Optional, presentation-only additions from the active curated module.
	// Keep the winning base layout intact and make no resource demands when the
	// module is disabled. Portrait placement requires its own reviewed layout.
	const auto conveniencePath = JsonPath::builtin("config/widgets/nhConvenience.json");
	if(!portraitLayout && CResourceHandler::get()->existsResource(conveniencePath))
	{
		const JsonNode convenience(conveniencePath);
		// build() also reads object-level dimensions. Use a sanitized object,
		// not a bare items array, without admitting addon dimensions/libraries.
		JsonNode additions;
		additions["items"] = convenience["items"];
		build(additions);
	}
	addUsedEvents(KEYBOARD);

	updateMapLayerButtonIcon();
	updateMapLayerButtonsHelp();
}

void AdventureMapWidget::onMapViewMoved(const Rect & visibleArea, int newMapLevel)
{
	if(mapLevel == newMapLevel)
		return;

	mapLevel = newMapLevel;
	updateActiveState();
}

Rect AdventureMapWidget::readSourceArea(const JsonNode & source, const JsonNode & sourceCommon)
{
	const auto & input = source.isNull() ? sourceCommon : source;

	return readArea(input, Rect(Point(0, 0), Point(800, 600)));
}

Rect AdventureMapWidget::readTargetArea(const JsonNode & source)
{
	if(subwidgetSizes.empty())
		return readArea(source, pos);
	return readArea(source, subwidgetSizes.back());
}

Rect AdventureMapWidget::readArea(const JsonNode & source, const Rect & boundingBox)
{
	const auto & object = source.Struct();

	if(object.count("left") + object.count("width") + object.count("right") != 2)
		logGlobal->error("Invalid area definition in widget! Unable to load width!");

	if(object.count("top") + object.count("height") + object.count("bottom") != 2)
		logGlobal->error("Invalid area definition in widget! Unable to load height!");

	int left = source["left"].Integer();
	int width = source["width"].Integer();
	int right = source["right"].Integer();

	int top = source["top"].Integer();
	int height = source["height"].Integer();
	int bottom = source["bottom"].Integer();

	Point topLeft(left, top);
	Point dimensions(width, height);

	if(source["left"].isNull())
		topLeft.x = boundingBox.w - right - width;

	if(source["width"].isNull())
		dimensions.x = boundingBox.w - right - left;

	if(source["top"].isNull())
		topLeft.y = boundingBox.h - bottom - height;

	if(source["height"].isNull())
		dimensions.y = boundingBox.h - bottom - top;

	return Rect(topLeft + boundingBox.topLeft(), dimensions);
}

bool AdventureMapWidget::fitsScreen(const JsonNode & bounds) const
{
	if (!bounds["heightMin"].isNull() && bounds["heightMin"].Integer() >= pos.h)
		return false;
	if (!bounds["heightMax"].isNull() && bounds["heightMax"].Integer() < pos.h)
		return false;
	if (!bounds["widthMin"].isNull() && bounds["widthMin"].Integer() >= pos.w)
		return false;
	if (!bounds["widthMax"].isNull() && bounds["widthMax"].Integer() < pos.w)
		return false;
	return true;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildInfobox(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	// The layout names the screen heights that leave free space above the box.
	const auto & experienceRow = input["experienceRow"];
	infoBar = std::make_shared<CInfoBar>(area, !experienceRow.isNull() && fitsScreen(experienceRow));
	return infoBar;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildMapImage(const JsonNode & input)
{
	Rect targetArea = readTargetArea(input["area"]);
	Rect sourceArea = readSourceArea(input["sourceArea"], input["area"]);
	ImagePath path = ImagePath::fromJson(input["image"]);

	if (vstd::contains(playerColoredImages, path))
		return std::make_shared<FilledTexturePlayerIndexed>(path, targetArea, sourceArea);
	else
		return std::make_shared<CFilledTexture>(path, targetArea, sourceArea);
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildMapContainer(const JsonNode & input)
{
	auto position = readTargetArea(input["area"]);
	std::shared_ptr<CAdventureMapContainerWidget> result;

	if (!fitsScreen(input["exists"]))
		return nullptr;
	if (input["tournamentOnly"].Bool() && !GAME->interface()->cb->getTournament())
		return nullptr;

	if (input["overlay"].Bool())
		result = std::make_shared<CAdventureMapOverlayWidget>();
	else
		result = std::make_shared<CAdventureMapContainerWidget>();

	result->disableCondition = input["hideWhen"].String();

	result->moveBy(position.topLeft());
	subwidgetSizes.push_back(position);
	for(const auto & entry : input["items"].Vector())
	{
		auto widget = buildWidget(entry);
		// This builder deliberately omits containers outside their screen-size
		// bounds. Nested omissions must not become null children of the parent.
		// Do not conceal a missing/unknown builder for another widget type.
		if(!widget && entry["type"].String() == "adventureMapContainer" && !entry["exists"].isNull())
			continue;

		addWidget(entry["name"].String(), widget);
		result->ownedChildren.push_back(widget);

		// FIXME: remove cast and replace it with better check
		if (std::dynamic_pointer_cast<CLabel>(widget) || std::dynamic_pointer_cast<CLabelGroup>(widget))
			result->addChild(widget.get(), true);
		else
			result->addChild(widget.get(), false);
	}
	subwidgetSizes.pop_back();

	return result;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildMapGameArea(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	mapView = std::make_shared<MapView>(area.topLeft(), area.dimensions());
	return mapView;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildMapHeroList(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	subwidgetSizes.push_back(area);

	Rect item = readTargetArea(input["item"]);

	Point itemOffset(input["itemsOffset"]["x"].Integer(), input["itemsOffset"]["y"].Integer());
	int itemsCount = input["itemsCount"].Integer();

	auto result = std::make_shared<CHeroList>(itemsCount, area, item.topLeft() - area.topLeft(), itemOffset, GAME->interface()->localState->getWanderingHeroes().size());


	if(!input["scrollUp"].isNull())
		result->setScrollUpButton(std::dynamic_pointer_cast<CButton>(buildMapButton(input["scrollUp"])));

	if(!input["scrollDown"].isNull())
		result->setScrollDownButton(std::dynamic_pointer_cast<CButton>(buildMapButton(input["scrollDown"])));

	subwidgetSizes.pop_back();

	heroList = result;
	return result;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildMapIcon(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	size_t index = input["index"].Integer();
	size_t perPlayer = input["perPlayer"].Integer();

	return std::make_shared<CAdventureMapIcon>(area.topLeft(), AnimationPath::fromJson(input["image"]), index, perPlayer);
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildMapTownList(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	subwidgetSizes.push_back(area);

	Rect item = readTargetArea(input["item"]);
	Point itemOffset(input["itemsOffset"]["x"].Integer(), input["itemsOffset"]["y"].Integer());
	int itemsCount = input["itemsCount"].Integer();

	auto result = std::make_shared<CTownList>(itemsCount, area, item.topLeft() - area.topLeft(), itemOffset, GAME->interface()->localState->getOwnedTowns().size());


	if(!input["scrollUp"].isNull())
		result->setScrollUpButton(std::dynamic_pointer_cast<CButton>(buildMapButton(input["scrollUp"])));

	if(!input["scrollDown"].isNull())
		result->setScrollDownButton(std::dynamic_pointer_cast<CButton>(buildMapButton(input["scrollDown"])));

	subwidgetSizes.pop_back();

	townList = result;
	return result;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildMinimap(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	minimap = std::make_shared<CMinimap>(area);
	return minimap;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildResourceDateBar(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	auto image = ImagePath::fromJson(input["image"]);

	const bool portraitLayout = pos.w < pos.h && settings["video"]["allowPortrait"].Bool();
	const int reserve = portraitLayout ? 0 : additionalResourceReserve(area.w);
	auto result = std::make_shared<CResDataBar>(image, area.topLeft());
	result->setAdventureLayout(area.dimensions(), reserve);

	for (const auto & i : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		const auto & node = input[i.toResource()->getJsonKey()];

		if(node.isNull())
			continue;

		result->setResourcePosition(i, Point(node["x"].Integer(), node["y"].Integer()));
	}

	result->setDatePosition(Point(input["date"]["x"].Integer(), input["date"]["y"].Integer()));

	return result;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildStatusBar(const JsonNode & input)
{
	Rect area = readTargetArea(input["area"]);
	auto image = ImagePath::fromJson(input["image"]);

	auto background = std::make_shared<CFilledTexture>(image, area);

	return CGStatusBar::create(background);
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildTexturePlayerColored(const JsonNode & input)
{
	logGlobal->debug("Building widget CFilledTexture");
	Rect area = readTargetArea(input["area"]);
	return std::make_shared<FilledTexturePlayerColored>(area);
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildResourceAdditional(const JsonNode & input)
{
	OBJECT_CONSTRUCTION;

	logGlobal->debug("Building widget ResourceAdditional");
	Rect area = readTargetArea(input["area"]);
	auto obj = std::make_shared<CIntObject>();

	const int fullWidth = area.w + legacyResourceBarWidth;
	constexpr int railWidth = 3;
	const int mapWidth = CResDataBar::adventureMapAreaWidth(fullWidth);
	// Fill through the lower edge before assembling the straight native rim.
	auto texture = std::make_shared<FilledTexturePlayerColored>(Rect(area.topLeft(),
		Point(mapWidth, area.h + railWidth)));
	addWidget("", texture);
	obj->addChild(texture.get());

	const auto addRail = [&](const Rect & target, const Rect & source)
	{
		auto rail = std::make_shared<CFilledTexture>(ImagePath::builtin("AdvMap.pcx"), target, source);
		addWidget("", rail);
		obj->addChild(rail.get());
	};
	addRail(Rect(area.x - railWidth, area.y, railWidth, area.h + railWidth), Rect(0, 500, 3, 32));
	addRail(Rect(area.x + mapWidth - railWidth, area.y, railWidth, area.h + railWidth), Rect(0, 500, 3, 32));
	addRail(Rect(area.x - railWidth, area.y + area.h, mapWidth + railWidth, railWidth), Rect(185, 597, 160, 3));

	const int reserve = additionalResourceReserve(fullWidth);
	int right = area.x + CResDataBar::adventureLeftOffset(fullWidth, reserve);
	int remainingSpace = reserve;
	for(const auto & resource : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		if(resource.getNum() < GameConstants::RESOURCE_QUANTITY)
			continue;

		if(remainingSpace < additionalResourceCellWidth)
			break;

		right -= additionalResourceCellWidth;
		auto res = std::make_shared<CResDataBar>(ImagePath::builtin("ResBarElement"), Point(right, area.y));
		res->setAdditionalAdventureLayout(area.h);
		res->setResourcePosition(resource, Point(35, 3));
		addWidget("", res);
		obj->addChild(res.get());

		auto resIcon = std::make_shared<CAnimImage>(AnimationPath::builtin("SMALRES"), GameResID(resource), 0, res->pos.x + 4, res->pos.y + 2);
		addWidget("", resIcon);
		obj->addChild(resIcon.get());

		remainingSpace -= additionalResourceCellWidth;
	}
	return obj;
}

std::shared_ptr<CIntObject> AdventureMapWidget::buildTournamentCounter(const JsonNode & input)
{
	tournamentCounter = std::make_shared<TournamentCounter>(readTargetArea(input["area"]), infoBar);
	return tournamentCounter;
}

std::shared_ptr<CHeroList> AdventureMapWidget::getHeroList()
{
	return heroList;
}

std::shared_ptr<CTownList> AdventureMapWidget::getTownList()
{
	return townList;
}

std::shared_ptr<CMinimap> AdventureMapWidget::getMinimap()
{
	return minimap;
}

std::shared_ptr<MapView> AdventureMapWidget::getMapView()
{
	return mapView;
}

std::shared_ptr<CInfoBar> AdventureMapWidget::getInfoBar()
{
	return infoBar;
}

std::shared_ptr<TournamentCounter> AdventureMapWidget::getTournamentCounter()
{
	return tournamentCounter;
}

void AdventureMapWidget::setPlayerColor(const PlayerColor & player)
{
	setPlayerChildren(this, player);
}

void AdventureMapWidget::setPlayerChildren(CIntObject * widget, const PlayerColor & player)
{
	for(auto & entry : widget->children)
	{
		auto container = dynamic_cast<CAdventureMapContainerWidget *>(entry);
		auto icon = dynamic_cast<CAdventureMapIcon *>(entry);
		auto button = dynamic_cast<CButton *>(entry);
		auto resDataBar = dynamic_cast<CResDataBar *>(entry);
		auto textureColored = dynamic_cast<FilledTexturePlayerColored *>(entry);
		auto textureIndexed = dynamic_cast<FilledTexturePlayerIndexed *>(entry);

		if(button)
			button->setPlayerColor(player);

		if(resDataBar)
			resDataBar->setPlayerColor(player);

		if(icon)
			icon->setPlayerColor(player);

		if(container)
			setPlayerChildren(container, player);

		if(textureColored)
			textureColored->setPlayerColor(player);

		if(textureIndexed)
			textureIndexed->setPlayerColor(player);

		if(entry)
			setPlayerChildren(entry, player);
	}

	redraw();
}

CAdventureMapIcon::CAdventureMapIcon(const Point & position, const AnimationPath & animation, size_t index, size_t iconsPerPlayer)
	: index(index)
	, iconsPerPlayer(iconsPerPlayer)
{
	OBJECT_CONSTRUCTION;
	pos += position;
	image = std::make_shared<CAnimImage>(animation, index);
}

void CAdventureMapIcon::setPlayerColor(const PlayerColor & player)
{
	image->setFrame(index + player.getNum() * iconsPerPlayer);
}

void CAdventureMapOverlayWidget::show(Canvas & to)
{
	CIntObject::showAll(to);
}

void AdventureMapWidget::updateActiveStateChildren(CIntObject * widget)
{
	for(auto & entry : widget->children)
	{
		auto container = dynamic_cast<CAdventureMapContainerWidget *>(entry);

		if (container)
		{
			if (container->disableCondition == "heroAwake")
				container->setEnabled(!shortcuts->optionHeroSleeping());

			if (container->disableCondition == "heroSleeping")
				container->setEnabled(shortcuts->optionHeroSleeping());

			if (container->disableCondition == "heroGround")
				container->setEnabled(!shortcuts->optionHeroBoat(EPathfindingLayer::SAIL) && !shortcuts->optionHeroBoat(EPathfindingLayer::AIR) && !shortcuts->optionHeroBoat(EPathfindingLayer::AVIATE));

			if (container->disableCondition == "heroBoat")
				container->setEnabled(shortcuts->optionHeroBoat(EPathfindingLayer::SAIL));

			if (container->disableCondition == "heroAirship")
				container->setEnabled(shortcuts->optionHeroBoat(EPathfindingLayer::AVIATE));

			if (container->disableCondition == "mapViewMode")
				container->setEnabled(shortcuts->optionInWorldView());

			if (container->disableCondition == "worldViewMode")
				container->setEnabled(!shortcuts->optionInWorldView());

			const auto & mapLayers = GAME->interface()->cb->getMapHeader()->mapLayers;
			MapLayerId currentLayer = mapLayers.at(shortcuts->optionMapLevel());

			int mapLevelNext = (shortcuts->optionMapLevel() + 1) % GAME->interface()->cb->getMapHeader()->levels();
			MapLayerId nextLayer = mapLayers.at(mapLevelNext);

			if (container->disableCondition == "mapLayerSurface")
				container->setEnabled(currentLayer == MapLayerId::SURFACE);
			else if (container->disableCondition == "mapLayerUnderground")
				container->setEnabled(nextLayer == MapLayerId::SURFACE);
			else if (container->disableCondition == "mapLayerOther")
				container->setEnabled(nextLayer != MapLayerId::SURFACE && nextLayer != MapLayerId::UNDERGROUND);

			updateActiveStateChildren(container);
		}
	}
}

void AdventureMapWidget::updateActiveState()
{
	updateMapLayerButtonIcon();
	updateActiveStateChildren(this);

	for (auto entry: shortcuts->getShortcuts())
		setShortcutBlocked(entry.shortcut, !entry.isEnabled);

	updateMapLayerButtonsHelp();
}

void AdventureMapWidget::updateMapLayerButtonsHelp()
{
	if(!settings["general"]["enableUiEnhancements"].Bool())
		return;

	int mapLevelNext = (mapLevel + 1) % GAME->interface()->cb->getMapHeader()->levels();
	auto currentLevel = GAME->interface()->cb->getMapHeader()->mapLayers.at(mapLevel);
	auto nextLevel = GAME->interface()->cb->getMapHeader()->mapLayers.at(mapLevelNext);

	for (auto & widgetname : { "buttonUnderground", "buttonSurface", "buttonLayerOther" })
	{
		if (auto w = widget<CButton>(widgetname))
		{
			auto replaceText = [&](auto & text){
				text.replaceTextID(currentLevel.toEntity(LIBRARY)->getNameTextID());
				text.replaceNumber(mapLevel);
				text.replaceTextID(nextLevel.toEntity(LIBRARY)->getNameTextID());
				text.replaceNumber(mapLevelNext);
			};
			auto hoverText = MetaString::createFromTextID("vcmi.adventureMap.layer.hover");
			replaceText(hoverText);
			auto helpText = MetaString::createFromTextID("vcmi.adventureMap.layer.help");
			replaceText(helpText);
			w->setHelp({hoverText.toString(&GAME->translator()), helpText.toString(&GAME->translator())});
			
			// Refresh hover state using current cursor position so statusbar updates immediately
			Point cursor = ENGINE->getCursorPosition();
			bool inside = w->pos.isInside(cursor);
			w->hover(inside);
		}
	}
}

void AdventureMapWidget::updateMapLayerButtonIcon()
{
	int mapLevelNext = (mapLevel + 1) % GAME->interface()->cb->getMapHeader()->levels();
	auto nextLevel = GAME->interface()->cb->getMapHeader()->mapLayers.at(mapLevelNext);
	auto nextLayerType = nextLevel.toEntity(LIBRARY);
	auto layerIcon = nextLayerType->getIcon();

	for (auto & widgetName : { "buttonLayerOther", "worldViewOther" })
	{
		if (auto w = widget<CButton>(widgetName))
		{
			AnimationPath targetAnim;
			if (!layerIcon.empty())
			{
				std::string animName = "adventureLayersButton_" + layerIcon;
				targetAnim = AnimationPath::builtin(animName);
				auto assetGenerator = ENGINE->renderHandler().getAssetGenerator();
				auto animationPath = AnimationPath::builtin("SPRITES/" + animName);
				if (!assetGenerator->hasAnimationFile(animationPath))
				{
					auto layout = assetGenerator->createAdventureMapButton(ImagePath::builtin(layerIcon), defaultLayerOtherGenerateSmall);
					assetGenerator->addAnimationFile(animationPath, layout);
					ENGINE->renderHandler().updateGeneratedAssets();
				}
			}
			else if (!defaultLayerOtherImage.empty())
				targetAnim = AnimationPath::builtin(defaultLayerOtherImage);
			if (!targetAnim.empty())
				w->setImage(targetAnim, true);
		}
	}
}
