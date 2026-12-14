# SPDX-License-Identifier: GPL-2.0-or-later
"""Allow the pure scanner contract tests to run without a local detector."""
import os
from pathlib import Path
import unittest


class _MissingArchive(os.PathLike):
    """Skip only at the point a test actually opens or passes the archive.

    Several suites also exercise early denials. They must still run, even
    when their shared setup imports or forwards the unused archive argument.
    """

    def __fspath__(self):
        raise unittest.SkipTest('Set NH_CREDENTIAL_TEST_ARCHIVE to the pinned scanner archive')

    __str__ = __fspath__


# Invalid *configured* archives must reach the normal verification checks.
_path = os.environ.get('NH_CREDENTIAL_TEST_ARCHIVE')
ARCHIVE = Path(_path) if _path is not None else _MissingArchive()
