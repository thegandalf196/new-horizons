/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/filesystem/ResourcePath.h"

#include <functional>

class CIntObject;
class CPicture;
class Point;
class Rect;

std::shared_ptr<CPicture> createMageGuildExteriorHotspot(const ImagePath & image, const Point & position, ObjectInstanceID town,
	std::function<bool(const Point &, int)> excludesInput);
std::shared_ptr<CIntObject> createMageGuildResearchHotspot(ObjectInstanceID town, const std::vector<Rect> & scrollAreas);
