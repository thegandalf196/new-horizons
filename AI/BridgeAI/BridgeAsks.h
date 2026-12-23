/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BridgeJson.h"

class CCallback;

namespace bridge
{
/// Answers one question about the visible world. Never sends anything to the server.
JsonNode answerAsk(const std::string & name, Fields & fields, CCallback & cb);
std::vector<std::string> askNames();
}
