/* New Horizons client startup. GPL-2.0-or-later. */
#pragma once

namespace clientStartup
{
/// The file system skips an archive that is not there, so the game would run without its pictures.
/// Throws DataLoadingException when the New Horizons artwork package is missing.
void requireArtPackage();
void verifyGameResources();
void notifyLauncherReady();
}
