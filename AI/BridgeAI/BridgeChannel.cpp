/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BridgeChannel.h"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace bridge
{
namespace
{
int remaining(std::optional<Channel::Clock::time_point> deadline)
{
	if(!deadline)
		return -1;
	const auto left = std::chrono::ceil<std::chrono::milliseconds>(*deadline - Channel::Clock::now()).count();
	return static_cast<int>(std::clamp<int64_t>(left, 0, 1 << 30));
}
}

Channel::Channel()
	: event(::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC))
{
}

Channel::~Channel()
{
	close();
	if(event >= 0)
		::close(event);
}

void Channel::close()
{
	if(socket >= 0)
		::close(socket);
	socket = -1;
}

std::string Channel::open(const std::string & folder, const std::string & name)
{
	if(event < 0)
		return "no event descriptor";
	const int directory = ::open(folder.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
	if(directory < 0)
		return "cannot open the bridge folder: " + std::string(std::strerror(errno));
	// A socket address holds about 107 characters; the descriptor's path stays short.
	const std::string path = "/proc/self/fd/" + std::to_string(directory) + "/" + name;
	sockaddr_un address{};
	address.sun_family = AF_UNIX;
	std::string problem;
	if(path.size() >= sizeof(address.sun_path))
		problem = "the socket name is too long";
	else
	{
		std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
		socket = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
		if(socket < 0 || ::connect(socket, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0)
		{
			problem = "cannot connect to the controller: " + std::string(std::strerror(errno));
			close();
		}
	}
	::close(directory);
	return problem;
}

bool Channel::send(const std::string & line)
{
	const std::string bytes = line + '\n';
	const auto deadline = Clock::now() + std::chrono::seconds(10);
	size_t sent = 0;
	while(connected() && sent < bytes.size())
	{
		const auto count = ::send(socket, bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
		if(count > 0)
		{
			sent += static_cast<size_t>(count);
			continue;
		}
		if(count < 0 && errno == EINTR)
			continue;
		pollfd ready{socket, POLLOUT, 0};
		if(count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK) || Clock::now() >= deadline
			|| ::poll(&ready, 1, remaining(deadline)) == 0)
			close();
	}
	return connected();
}

Channel::Outcome Channel::receive(std::string & line, std::optional<Clock::time_point> deadline)
{
	while(true)
	{
		uint64_t signals = 0;
		if(::read(event, &signals, sizeof(signals)) == sizeof(signals))
			return Outcome::WOKEN;
		if(const auto end = buffer.find('\n'); end != std::string::npos)
		{
			line = buffer.substr(0, end);
			buffer.erase(0, end + 1);
			if(std::exchange(oversized, false) || line.size() > maximumLine)
				return Outcome::OVERSIZED;
			return Outcome::LINE;
		}
		if(buffer.size() > maximumLine)
		{
			// The rest of an oversized line is dropped as it arrives.
			oversized = true;
			buffer.clear();
		}
		if(!connected())
			return Outcome::CLOSED;
		std::array<pollfd, 2> ready{pollfd{socket, POLLIN, 0}, pollfd{event, POLLIN, 0}};
		const int count = ::poll(ready.data(), ready.size(), remaining(deadline));
		if(count == 0)
			return Outcome::TIMEOUT;
		if(count < 0 || !ready[0].revents)
			continue;
		std::array<char, 65536> chunk{};
		const auto size = ::recv(socket, chunk.data(), chunk.size(), 0);
		if(size > 0)
			buffer.append(chunk.data(), static_cast<size_t>(size));
		else if(size == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK))
			close();
	}
}

void Channel::wake()
{
	const uint64_t one = 1;
	if(::write(event, &one, sizeof(one)) != sizeof(one))
		logAi->warn("BridgeAI: the waiting controller thread could not be woken");
}
}
