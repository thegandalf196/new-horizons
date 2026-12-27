/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ArtifactPopupText.h"

#include "ArtifactUtils.h"
#include "CArtifact.h"
#include "../../GameLibrary.h"
#include "../../texts/CGeneralTextHandler.h"

namespace artifactPopupText
{
namespace
{
std::string heroSlotTextID(const ArtifactPosition & slot)
{
	switch(slot.num)
	{
	case ArtifactPosition::HEAD:
		return "vcmi.wiki.artifact.slot.head";
	case ArtifactPosition::SHOULDERS:
		return "vcmi.wiki.artifact.slot.shoulders";
	case ArtifactPosition::NECK:
		return "vcmi.wiki.artifact.slot.neck";
	case ArtifactPosition::RIGHT_HAND:
		return "vcmi.wiki.artifact.slot.rightHand";
	case ArtifactPosition::LEFT_HAND:
		return "vcmi.wiki.artifact.slot.leftHand";
	case ArtifactPosition::TORSO:
		return "vcmi.wiki.artifact.slot.torso";
	case ArtifactPosition::RIGHT_RING:
	case ArtifactPosition::LEFT_RING:
		return "new-horizons.artifact.slot.ring";
	case ArtifactPosition::FEET:
		return "vcmi.wiki.artifact.slot.feet";
	case ArtifactPosition::MISC1:
	case ArtifactPosition::MISC2:
	case ArtifactPosition::MISC3:
	case ArtifactPosition::MISC4:
	case ArtifactPosition::MISC5:
		return "vcmi.wiki.artifact.slot.misc";
	case ArtifactPosition::MACH1:
	case ArtifactPosition::MACH2:
	case ArtifactPosition::MACH3:
	case ArtifactPosition::MACH4:
		return "vcmi.wiki.artifact.slot.warMachine";
	case ArtifactPosition::SPELLBOOK:
		return "vcmi.wiki.artifact.slot.spellbook";
	default:
		return {};
	}
}

std::vector<std::string> slotTextIDs(const CArtifact & artifact)
{
	const auto & slots = artifact.getPossibleSlots();
	const auto has = [&slots](ArtBearer bearer)
	{
		const auto found = slots.find(bearer);
		return found != slots.end() && !found->second.empty();
	};
	if(has(ArtBearer::HERO))
	{
		std::vector<ArtifactPosition> filled = slots.at(ArtBearer::HERO);
		vstd::concatenate(filled, artifact.getAlsoOccupied());
		if(!artifact.getAlsoOccupied().empty() && vstd::contains(filled, ArtifactPosition(ArtifactPosition::RIGHT_HAND))
			&& vstd::contains(filled, ArtifactPosition(ArtifactPosition::LEFT_HAND)))
		{
			vstd::erase_if(filled, [](const ArtifactPosition & slot)
				{ return slot == ArtifactPosition::RIGHT_HAND || slot == ArtifactPosition::LEFT_HAND; });
			std::vector<std::string> result = {"new-horizons.artifact.slot.bothHands"};
			for(const auto & slot : filled)
				result.push_back(heroSlotTextID(slot));
			return result;
		}
		std::vector<std::string> result;
		for(const auto & slot : filled)
			result.push_back(heroSlotTextID(slot));
		return result;
	}
	if(has(ArtBearer::COMMANDER))
		return {"vcmi.bonusSource.commander"};
	if(has(ArtBearer::CREATURE))
		return {"new-horizons.artifact.slot.creature"};
	return {"vcmi.wiki.artifact.slot.backpack"};
}

/// Many descriptions begin with their own "{Title}" line, others with the first sentence.
std::string withoutTitle(const std::string & text)
{
	if(text.empty() || text.front() != '{')
		return text;
	const auto end = text.find('}');
	if(end == std::string::npos)
		return text;
	const auto body = text.find_first_not_of(" \r\n", end + 1);
	if(body == std::string::npos)
		return {};
	const auto lineBreak = text.find('\n', end + 1);
	return lineBreak < body ? text.substr(body) : text;
}
}

std::string slotNames(const CArtifact & artifact)
{
	std::vector<std::string> names;
	for(const auto & textID : slotTextIDs(artifact))
	{
		const std::string name = textID.empty() ? std::string() : LIBRARY->generaltexth->translate(textID);
		if(!name.empty() && !vstd::contains(names, name))
			names.push_back(name);
	}
	return boost::algorithm::join(names, ", ");
}

std::string withHeader(const CArtifact & artifact, const std::string & text)
{
	std::string result = "{" + artifact.getNameTranslated() + "}\n{#A9A9A9|" + slotNames(artifact) + "}";
	const std::string body = withoutTitle(text);
	return body.empty() ? result : result + "\n\n" + body;
}

std::string describe(const CArtifact & artifact, SpellID scrollSpell)
{
	std::string text = artifact.getDescriptionTranslated();
	if(artifact.isScroll())
		ArtifactUtils::insertScrrollSpellName(text, scrollSpell);
	return withHeader(artifact, text);
}
}
