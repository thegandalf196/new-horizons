/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/serializer/SaveFormatError.h"

/// What the list of saved games does with a file.
namespace saveReading
{
enum class Outcome
{
	READ,       ///< can be loaded
	NEWER,      ///< made by a newer version: shown grey, never offered for deletion
	OUTDATED,   ///< in a format below the minimum: the only kind that the list offers to delete
	UNREADABLE, ///< damaged, or it needs content that is not enabled: left out and kept
};

struct Result
{
	Outcome outcome = Outcome::READ;
	int format = 0; ///< of a save in another format
	std::string error;
};

/// Runs `read`, which reads the header of a save, and tells the cases apart by the type of the error.
template<typename Read>
Result attempt(Read && read)
{
	try
	{
		read();
		return {};
	}
	catch(const SaveTooNewError & e)
	{
		return {Outcome::NEWER, e.format, e.what()};
	}
	catch(const SaveTooOldError & e)
	{
		return {Outcome::OUTDATED, e.format, e.what()};
	}
	catch(const std::exception & e) // NOSONAR: malformed saves can throw several exception types
	{
		return {Outcome::UNREADABLE, 0, e.what()};
	}
}
}
