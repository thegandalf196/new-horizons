/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

/// A saved game that is whole, but in a format which this version does not read.
class DLL_LINKAGE SaveFormatError : public std::runtime_error
{
public:
	const int format;

	SaveFormatError(const std::string & message, int format);
	~SaveFormatError() override;
};

/// Written by a newer version of the game, which can still load it.
class DLL_LINKAGE SaveTooNewError : public SaveFormatError
{
public:
	SaveTooNewError(const std::string & file, int format);
	~SaveTooNewError() override;
};

/// Written in a format below the oldest one that this version and later ones load.
class DLL_LINKAGE SaveTooOldError : public SaveFormatError
{
public:
	SaveTooOldError(const std::string & file, int format);
	~SaveTooOldError() override;
};
