/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <chrono>
#include <optional>
#include <string>

namespace bridge
{
/// One newline-delimited text stream over a Unix socket in a folder the operator names. The game
/// connects; it never listens. Used by the worker thread only, except wake().
class Channel
{
	int socket = -1;
	int event = -1;
	std::string buffer;
	bool oversized = false;
public:
	static constexpr size_t maximumLine = 1 << 20;
	enum class Outcome { LINE, OVERSIZED, WOKEN, TIMEOUT, CLOSED };
	using Clock = std::chrono::steady_clock;

	Channel();
	~Channel();
	Channel(const Channel &) = delete;
	Channel & operator=(const Channel &) = delete;

	/// Empty text on success, otherwise the reason.
	std::string open(const std::string & folder, const std::string & name);
	bool connected() const { return socket >= 0; }
	void close();
	/// False when the controller is gone or does not read for ten seconds.
	bool send(const std::string & line);
	Outcome receive(std::string & line, std::optional<Clock::time_point> deadline);
	/// Ends a receive() from another thread, now or the next time it is called.
	void wake();
};
}
