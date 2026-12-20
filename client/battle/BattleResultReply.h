/*
 * BattleResultReply.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

/// A displayed result does not necessarily have a server confirmation query.
template<typename Sender>
void sendBattleResultReply(int selection, QueryID queryID, const Sender & sender)
{
	if(queryID != QueryID::NONE)
		sender(selection, queryID);
}

// The result dialog may already have retired this interface when the server
// publishes its final recovery receipt. A newer battle owns its own transcript.
template<typename Interface, typename Lines>
void displayLiveBattleLog(std::shared_ptr<Interface> interface, BattleID battleID, const Lines & lines)
{
	if(interface && interface->getBattleID() == battleID)
		interface->displayBattleLog(lines);
}
