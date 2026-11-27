/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsFortressSerialization.h"
#include "../../json/JsonNode.h"
namespace newHorizonsHeroes
{
bool requiresFortressSpecialtyFormat(const JsonNode & document)
{
	const auto claims = [](const JsonNode & rules)
	{
		if(!rules.isStruct()) return false;
		const auto & starts = rules["startingSkills"];
		if(starts.isStruct())
		{
			const auto & books = starts["startingBookReplacements"];
			if(books.isStruct() && (books.Struct().contains("core:voy") || books.Struct().contains("core:merist")))
				return true;
		}
		const auto & row = rules["revisedSpecialties"];
		if(!row.isStruct()) return false;
		for(const auto * key : {"fortressLevelScaling", "marshSharpshooter", "holdout", "stoneGaze",
			"witheringHex", "hydraKeeper", "windWitch", "mending", "diligentStudent"})
			if(row.Struct().contains(key)) return true;
		return false;
	};
	if(claims(document)) return true;
	if(!document.isStruct() || !document.Struct().contains("heroes") || !document["heroes"].isStruct()) return false;
	return claims(document["heroes"]["newHorizons"]) || claims(document["heroes"]["newHorizonsPerks"]);
}
}
