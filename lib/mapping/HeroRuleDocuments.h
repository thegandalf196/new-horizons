/*
 * HeroRuleDocuments.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../json/JsonNode.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../serializer/WorldWriteChecks.h"

/// Runs a check on every different rules document held by the heroes of a map,
/// in the order of the heroes: imprisoned and garrisoned ones, then those off the map.
/// `documentOf` must return a reference to a document that outlives the check.
template<typename Objects, typename Pool, typename DocumentOf, typename Check>
void checkHeroRuleDocuments(const Objects & objects, const Pool & heroesPool, DocumentOf documentOf, Check check)
{
	CheckedRuleDocuments checked;
	const auto checkHero = [&](const CGHeroInstance & hero)
	{
		const JsonNode & document = documentOf(hero);
		if(checked.isNew(document))
			check(document);
	};
	for(const auto & object : objects)
		if(const auto * hero = dynamic_cast<const CGHeroInstance *>(object.get()))
			checkHero(*hero);
	for(const auto & hero : heroesPool)
		if(hero)
			checkHero(*hero);
}
