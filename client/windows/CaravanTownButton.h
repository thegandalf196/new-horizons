/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

class CButton;
class CGarrisonInt;
class CGTownInstance;
class Point;

std::shared_ptr<CGarrisonInt> makeTownGarrison(const CGTownInstance * town);
std::shared_ptr<CButton> makeTownGarrisonActionButton(Point position, ObjectInstanceID town,
	const std::shared_ptr<CGarrisonInt> & garrison);
