/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BridgeJson.h"
#include "../../lib/callback/CGameInterface.h"

class CCallback;
class CGDwelling;
class CGHeroInstance;

namespace newHorizonsHeroes
{
struct CommandEnhancementOffer;
struct FourOfferProgressionOffer;
struct MasteryOffer;
struct PerkOfferCandidate;
}

namespace bridge
{
/// A question of the game, ready for the controller: its text, the replies the server accepts and
/// the one that is given when the controller does not decide.
struct Question
{
	enum class Channel { SELECTION, MASTERY, ENHANCEMENT, CHAMPION_CLASS };
	QueryID query = QueryID::NONE;
	Channel channel = Channel::SELECTION;
	JsonNode view;
	std::set<int> legal;
	int fallback = 0;
	/// Mastery, Command enhancement and champion class replies name the hero; the first two also the offer.
	ObjectInstanceID hero = ObjectInstanceID::NONE;
	int64_t serial = 0;
	/// Commands besides `answer` that make sense while this window is open.
	std::set<std::string> commands;
	/// Answered with the fallback without asking the controller.
	bool automatic = false;
};

Question plainQuestion(QueryID id, const std::string & kind);
Question levelQuestion(const CGHeroInstance & hero, PrimarySkill gained, const std::vector<SecondarySkill> & skills,
	const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID id);
Question fourOfferQuestion(CCallback & cb, const CGHeroInstance & hero, PrimarySkill gained,
	const newHorizonsHeroes::FourOfferProgressionOffer & offer, QueryID id);
Question masteryQuestion(const newHorizonsHeroes::MasteryOffer & offer, QueryID id);
Question enhancementQuestion(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID id);
Question championClassQuestion(const CGHeroInstance & hero, QueryID id);
Question dialogQuestion(const std::string & text, const std::vector<Component> & items, QueryID id,
	bool selection, bool cancel, const CGHeroInstance * visitor);
Question objectQuestion(CCallback & cb, QueryID id, const MetaString & title, const MetaString & description,
	const std::vector<ObjectInstanceID> & objects);
Question teleportQuestion(const TTeleportExitsList & exits, bool impassable, QueryID id);
/// A window that stays open while its commands are used; answer 0 closes it.
Question windowQuestion(QueryID id, const std::string & kind, std::set<std::string> commands);

/// Sends the reply through the callback that belongs to this kind of question.
void sendAnswer(CCallback & cb, const Question & question, int choice);
}
