/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsFactionEquipmentShop.h"
#include "NewHorizonsCapabilityRules.h"
#include "NewHorizonsRuleValidation.h"
#include "../artifact/CArtifact.h"
#include "../faction/CFaction.h"
#include <array>
#include <set>

namespace newHorizonsHeroes
{
void validateFactionEquipmentShop(const JsonNode & shop)
{
	if(!shop.Struct().contains("inventoryByFaction"))
		return;
	const auto & table = shop["inventoryByFaction"];
	detail::require(table.isStruct() && table.Struct().size() == 9, "nine local equipment shops");
	std::set<int> factions;
	for(const auto & [key, inventory] : table.Struct())
	{
		const int id = detail::resolve(FactionID::entityType(), key);
		const FactionID faction(id);
		const std::set<std::string> allowed{"core:castle", "core:rampart", "core:tower", "core:inferno",
			"core:necropolis", "core:dungeon", "core:stronghold", "core:fortress", "core:conflux"};
		detail::require(allowed.contains(key) && FactionID::encode(id) == key && faction.toFaction()
			&& factions.insert(id).second, "canonical unique equipment faction");
		detail::require(inventory.isVector() && inventory.Vector().size() == 3, "Ballista and two local variants");
		constexpr std::array creatures{CreatureID::BALLISTA, CreatureID::AMMO_CART, CreatureID::FIRST_AID_TENT};
		constexpr std::array slots{ArtifactPosition::MACH1, ArtifactPosition::MACH2, ArtifactPosition::MACH3};
		const std::array<ArtifactID, 3> originals{ArtifactID::BALLISTA, ArtifactID::AMMO_CART, ArtifactID::FIRST_AID_TENT};
		for(size_t i = 0; i < creatures.size(); ++i)
		{
			const auto & value = inventory.Vector()[i];
			detail::require(value.isString(), "equipment artifact identifier");
			const ArtifactID artifact(detail::resolve(ArtifactID::entityType(), value.String()));
			const auto * entity = artifact.toArtifact();
			detail::require(entity && entity->getWarMachine() == creatures[i], "equipment family in proper shop order");
			detail::require(i == 0 ? artifact == ArtifactID::BALLISTA : entity->manufacturingFaction() == faction,
				"local manufacturing identity or universal Ballista");
			detail::require(entity->getPossibleSlots().contains(ArtBearer::HERO), "hero equipment slot map");
			const auto & positions = entity->getPossibleSlots().at(ArtBearer::HERO);
			detail::require(positions.size() == 1 && positions.front() == slots[i], "one matching machine slot");
			detail::require(entity->getPrice() == originals[i].toArtifact()->getPrice(), "equal ordinary prices within equipment family");
		}
	}
}

bool requiresFactionEquipmentFormat(const JsonNode & rules)
{
	if(!rules.isStruct())
		return false;
	const auto hasEquipmentDevelopment = [](const JsonNode & development)
	{
		return development.isStruct() && development["revisedSpecialties"].isStruct()
			&& (development["revisedSpecialties"].Struct().contains("embalmer")
				|| development["revisedSpecialties"].Struct().contains("defaultHeroRosterReplacements"));
	};
	if((rules["warMachineShop"].isStruct() && rules["warMachineShop"].Struct().contains("inventoryByFaction"))
		|| hasEquipmentDevelopment(rules))
		return true;
	return rules["heroes"].isStruct() && hasEquipmentDevelopment(rules["heroes"]["newHorizons"]);
}

void validateFactionEquipmentSerialization(const JsonNode & rules, bool supported)
{
	if(!supported && requiresFactionEquipmentFormat(rules))
		throw std::runtime_error("Faction equipment rules require the equipment save format");
}

bool favoredMachineCovers(ArtifactID favored, ArtifactID offered)
{
	if(favored == offered)
		return true;
	const auto * entity = offered.toArtifact();
	return favored == ArtifactID::AMMO_CART && entity && entity->manufacturingFaction().hasValue()
		&& entity->getWarMachine() == CreatureID::AMMO_CART;
}

std::vector<ArtifactID> capabilityWarMachineShopInventory(const JsonNode & rules, FactionID faction)
{
	const auto ordinary = capabilityWarMachineShopInventory(rules);
	if(!requiresFactionEquipmentFormat(rules))
		return ordinary;
	detail::require(faction.hasValue() && faction.toFaction(), "valid local equipment shop faction");
	const auto & row = rules["warMachineShop"]["inventoryByFaction"][faction.toFaction()->getJsonKey()];
	std::vector<ArtifactID> result;
	for(const auto & item : row.Vector())
		result.emplace_back(detail::resolve(ArtifactID::entityType(), item.String()));
	return result;
}
}
