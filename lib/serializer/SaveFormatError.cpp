/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SaveFormatError.h"

SaveFormatError::SaveFormatError(const std::string & message, int format)
	: std::runtime_error(message)
	, format(format)
{
}

SaveFormatError::~SaveFormatError() = default;

SaveTooNewError::SaveTooNewError(const std::string & file, int format)
	: SaveFormatError("Error: this save was made by a newer version (format " + std::to_string(format) + "). File: '" + file + "'.", format)
{
}

SaveTooNewError::~SaveTooNewError() = default;

SaveTooOldError::SaveTooOldError(const std::string & file, int format)
	: SaveFormatError("Error: this save predates the current New Horizons rules (format " + std::to_string(format) + "); start a new game. File: '" + file + "'.", format)
{
}

SaveTooOldError::~SaveTooOldError() = default;
