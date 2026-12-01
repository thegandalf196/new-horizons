/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartStoresPresentation.h"
#include "SupportEquipmentPresentation.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/artifact/CartStores.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace cartStoresPresentation
{
namespace
{
std::string storesText(const CArtifactInstance & cart, const CGHeroInstance * holder)
{
	return std::to_string(newHorizonsCartStores::storesOf(cart, holder)) + "/"
		+ std::to_string(newHorizonsCartStores::maxCartStores(holder));
}

std::string benefitText(const CArtifactInstance & cart, const CGHeroInstance * holder, bool inBattle)
{
	if(!cart.getType()->manufacturingFaction().hasValue())
		return "The original Ammo Cart has no faction benefit.";
	if(newHorizonsCartStores::equippedCart(holder) != &cart)
		return "Faction benefit: inactive while the Cart is not equipped.";
	const std::string when = inBattle ? " this battle" : "";
	if(newHorizonsCartStores::hasCartStores(holder))
		return "Faction benefit: active" + when + ".";
	return "Faction benefit: inactive" + when + " (no Stores left); ammunition stays unlimited.";
}
}

std::string iconOverlay(const CArtifactInstance & cart, const CGHeroInstance * holder)
{
	return storesText(cart, holder);
}

bool empty(const CArtifactInstance & cart, const CGHeroInstance * holder)
{
	return newHorizonsCartStores::storesOf(cart, holder) <= 0;
}

std::string inspection(const CArtifactInstance & cart, const CGHeroInstance * holder, bool inBattle)
{
	const auto & type = *cart.getType();
	std::string result = type.manufacturingFaction().hasValue()
		? supportEquipmentPresentation::description(type, holder) : type.getDescriptionTranslated();
	result += "\n\nStores: " + storesText(cart, holder) + " (each battle uses 1).";
	result += "\n" + benefitText(cart, holder, inBattle);
	return result;
}
}
