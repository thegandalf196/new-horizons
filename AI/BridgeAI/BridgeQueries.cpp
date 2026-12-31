/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BridgeQueries.h"
#include "Observation.h"
#include "../ChampionClassChoice.h"
#include "../PerkChoice.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/NewHorizonsCommandOffer.h"
#include "../../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../../lib/entities/hero/NewHorizonsMasteryRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace bridge
{
namespace
{
JsonNode & offer(Question & question, int choice, const std::string & what)
{
	question.legal.insert(choice);
	JsonNode reply;
	reply["choice"] = number(int64_t{choice});
	reply["what"] = JsonNode(what);
	question.view["replies"].Vector().push_back(std::move(reply));
	return question.view["replies"].Vector().back();
}

void describe(JsonNode & reply, const std::string & name, const std::string & description)
{
	reply["name"] = JsonNode(LIBRARY->generaltexth->translate(name));
	reply["description"] = JsonNode(LIBRARY->generaltexth->translate(description));
}

void offerSkill(Question & question, int choice, const CGHeroInstance & hero, SecondarySkill skill)
{
	auto & reply = offer(question, choice, "skill");
	const int rank = hero.getSecSkillLevel(skill) + 1;
	reply["skill"] = JsonNode(shortKey(SecondarySkill::encode(skill.getNum())));
	reply["rank"] = number(int64_t{rank});
}

void offerPerk(Question & question, int choice, const newHorizonsHeroes::PerkOfferCandidate & perk)
{
	auto & reply = offer(question, choice, "perk");
	reply["perk"] = JsonNode(perk.selection.perkId);
	reply["name"] = JsonNode(perk.name);
	reply["description"] = JsonNode(perk.description);
}

Question levelUp(const CGHeroInstance & hero, PrimarySkill gained, QueryID id)
{
	auto question = plainQuestion(id, "level_up");
	question.view["hero"] = number(hero.id);
	question.view["level"] = number(int64_t{hero.level});
	question.view["gained"] = JsonNode(PrimarySkill::encode(gained.getNum()));
	return question;
}

/// The first offered choice is the default. An empty offer is closed with 0.
void settleDefault(Question & question)
{
	if(question.legal.empty())
		offer(question, 0, "continue");
	question.fallback = static_cast<int>(question.view["replies"].Vector().front()["choice"].Integer());
}
}

Question plainQuestion(QueryID id, const std::string & kind)
{
	Question question;
	question.query = id;
	question.view["query"] = number(int64_t{id.getNum()});
	question.view["kind"] = JsonNode(kind);
	return question;
}

Question levelQuestion(const CGHeroInstance & hero, PrimarySkill gained, const std::vector<SecondarySkill> & skills,
	const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID id)
{
	auto question = levelUp(hero, gained, id);
	for(size_t index = 0; index < skills.size(); ++index)
		if(skills[index] != SecondarySkill::NONE)
			offerSkill(question, static_cast<int>(index), hero, skills[index]);
	for(size_t index = 0; index < perks.size(); ++index)
		if(heroPerkAI::firstEligible(hero, std::span{&perks[index], 1u}))
			offerPerk(question, static_cast<int>(skills.size() + index), perks[index]);
	settleDefault(question);
	return question;
}

Question fourOfferQuestion(CCallback & cb, const CGHeroInstance & hero, PrimarySkill gained,
	const newHorizonsHeroes::FourOfferProgressionOffer & offered, QueryID id)
{
	auto question = levelUp(hero, gained, id);
	const auto & state = hero.getPerkState();
	for(const int choice : newHorizonsHeroes::legalFourOfferReplies(offered, state, newHorizonsHeroes::fourOfferCandidates(cb, hero)))
	{
		const auto selection = newHorizonsHeroes::fourOfferSelection(offered, state, choice);
		if(!selection)
			continue;
		if(selection->perk)
			offerPerk(question, choice, *selection->perk);
		else if(selection->skill != SecondarySkill::NONE)
			offerSkill(question, choice, hero, selection->skill);
		else
			offer(question, choice, "continue");
	}
	settleDefault(question);
	return question;
}

Question masteryQuestion(const newHorizonsHeroes::MasteryOffer & offered, QueryID id)
{
	auto question = plainQuestion(id, "mastery");
	question.channel = Question::Channel::MASTERY;
	question.hero = offered.hero;
	question.serial = static_cast<int64_t>(offered.sequence);
	question.view["hero"] = number(offered.hero);
	question.view["skill"] = JsonNode(shortKey(SecondarySkill::encode(offered.skill.getNum())));
	for(size_t index = 0; index < offered.options.size(); ++index)
	{
		const auto & option = offered.options[index];
		auto & reply = offer(question, static_cast<int>(index), "mastery");
		describe(reply, option.nameTextId, option.descriptionTextId);
		reply["description"] = JsonNode(newHorizonsHeroes::formatMasteryDescription(option, reply["description"].String()));
	}
	return question;
}

Question enhancementQuestion(const newHorizonsHeroes::CommandEnhancementOffer & offered, QueryID id)
{
	static constexpr std::array names{"readiness", "mobility", "counterattack", "weapon_drill", "guard_drill", "fortune",
		"courage", "endurance", "warding"};
	auto question = plainQuestion(id, "command_enhancement");
	question.channel = Question::Channel::ENHANCEMENT;
	question.hero = offered.hero;
	question.serial = offered.milestone;
	question.view["hero"] = number(offered.hero);
	for(size_t index = 0; index < offered.options.size(); ++index)
	{
		const auto kind = static_cast<size_t>(offered.options[index].enhancement);
		auto & reply = offer(question, static_cast<int>(index), kind < names.size() ? names[kind] : "enhancement");
		reply["amount"] = number(offered.options[index].contribution);
	}
	return question;
}

Question championClassQuestion(const CGHeroInstance & hero, QueryID id)
{
	auto question = plainQuestion(id, "champion_class");
	question.channel = Question::Channel::CHAMPION_CLASS;
	question.hero = hero.id;
	question.view["hero"] = number(hero.id);
	const auto & classes = hero.getChampionClassRules()->classes;
	for(size_t index = 0; index < classes.size(); ++index)
	{
		auto & reply = offer(question, static_cast<int>(index), "champion_class");
		reply["name"] = JsonNode(LIBRARY->generaltexth->translate(classes[index].nameTextID));
		reply["description"] = JsonNode(text(classes[index].description()));
	}
	question.fallback = championClassAI::choose(hero);
	return question;
}

Question dialogQuestion(const std::string & text, const std::vector<Component> & items, QueryID id,
	bool selection, bool cancel, const CGHeroInstance * visitor)
{
	auto question = plainQuestion(id, selection ? "choose_one" : cancel ? "yes_no" : "notice");
	question.view["text"] = JsonNode(text);
	if(selection)
	{
		for(size_t index = 0; index < items.size(); ++index)
			offer(question, static_cast<int>(index) + 1, "take")["item"] = component(items[index]);
		if(cancel || items.empty())
			offer(question, 0, "nothing");
		settleDefault(question);
		return question;
	}
	if(!items.empty())
		question.view["items"] = components(items);
	if(!cancel)
	{
		offer(question, 0, "continue");
		return question;
	}
	offer(question, 1, "yes");
	offer(question, 0, "no");
	question.fallback = 1;
	// Paying for a skill the visitor cannot advance would be a waste, so the default is to leave.
	if(visitor)
		for(const auto & item : items)
			if(item.type == ComponentType::SEC_SKILL)
			{
				const auto skill = item.subType.as<SecondarySkill>();
				const int rank = visitor->getSecSkillLevel(skill);
				if(rank ? rank >= MasteryLevel::EXPERT : !visitor->canLearnSkill(skill))
					question.fallback = 0;
			}
	return question;
}

Question objectQuestion(CCallback & cb, QueryID id, const MetaString & title, const MetaString & description,
	const std::vector<ObjectInstanceID> & objects)
{
	auto question = plainQuestion(id, "choose_object");
	question.view["title"] = JsonNode(text(title));
	question.view["text"] = JsonNode(text(description));
	for(const auto object : objects)
	{
		auto & reply = offer(question, object.getNum(), "object");
		if(const auto * target = cb.getObj(object, false))
			reply["pos"] = tile(target->visitablePos());
	}
	if(question.legal.empty())
		offer(question, -1, "nothing");
	settleDefault(question);
	return question;
}

Question teleportQuestion(const TTeleportExitsList & exits, bool impassable, QueryID id)
{
	auto question = plainQuestion(id, "teleport");
	question.view["passable"] = JsonNode(!impassable);
	offer(question, -1, "stay");
	if(!impassable)
		for(size_t index = 0; index < exits.size(); ++index)
		{
			auto & reply = offer(question, static_cast<int>(index), "exit");
			reply["object"] = number(exits[index].first);
			reply["pos"] = tile(exits[index].second);
		}
	question.fallback = -1;
	return question;
}

Question windowQuestion(QueryID id, const std::string & kind, std::set<std::string> commands)
{
	auto question = plainQuestion(id, kind);
	offer(question, 0, "close");
	question.commands = std::move(commands);
	for(const auto & command : question.commands)
		question.view["commands"].Vector().emplace_back(command);
	return question;
}

void sendAnswer(CCallback & cb, const Question & question, int choice)
{
	switch(question.channel)
	{
	case Question::Channel::MASTERY:
		cb.chooseHeroMastery(question.hero, question.query, static_cast<uint64_t>(question.serial), choice);
		break;
	case Question::Channel::ENHANCEMENT:
		cb.chooseCommandEnhancement(question.hero, question.query, question.serial, choice);
		break;
	case Question::Channel::CHAMPION_CLASS:
		cb.chooseForHero(question.hero, question.query, choice);
		break;
	case Question::Channel::SELECTION:
		cb.selectionMade(choice, question.query);
		break;
	}
}
}
