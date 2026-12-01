/*
 * IClient.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

class BattleID;
class BattleAction;
class BattleStateInfoForRetreat;
class PlayerColor;
struct CPackForServer;

class DLL_LINKAGE IClient
{
public:
	virtual std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor player, const BattleID & battleID, const BattleStateInfoForRetreat & battleState) = 0;
	virtual int sendRequest(const CPackForServer & request, PlayerColor player, bool waitTillRealize) = 0;
	/// Request IDs grow in sending order; this is the ID the next request will receive.
	virtual int nextRequestID() { return 0; }
	/// True while a request sent before `requestID` still waits for its PackageApplied.
	/// The authority answers a request only after every consequence of it, so a caller
	/// acting on an asynchronous event (e.g. a battle end) waits for these answers first.
	virtual bool awaitsRequestsBefore(int requestID) { return false; }
	virtual ~IClient() = default;
};
