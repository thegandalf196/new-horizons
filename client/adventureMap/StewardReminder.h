/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <functional>
#include <optional>
#include <string>

class PlayerState;

namespace stewardReminder
{
/// Warns first about paused governor service, then a vacant office with an
/// available hero. Governor reminders prefer an appointment available now;
/// otherwise they explain that the available hero must enter the town.
/// Historical stewardship retains its original eligible-hero vacancy reminder.
std::optional<std::string> pendingReminder(const PlayerState & player);
/// Ends the turn directly, or after the player confirms a pending reminder
/// when the adventure "stewardReminder" setting is enabled.
void confirmEndTurn(const std::function<void()> & endTurn);
}
