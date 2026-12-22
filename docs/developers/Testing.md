# Running tests

## Test programs never use your own profile

`vcmitest` and every other test program built from `test/main.cpp` load the
engine library. The library writes settings, logs, caches and saves into the
user's profile, so a test run in an ordinary account would overwrite the
player's own files. These programs therefore refuse to run unless the caller
names a directory for them:

```sh
profile=$(mktemp -d)
cd build/new-horizons-linux/bin
NH_ISOLATED_PROFILE_ROOT="$profile" ./vcmitest --gtest_filter='HeroOrderLifetime*'
```

`NH_ISOLATED_PROFILE_ROOT` must be the absolute path of an existing directory.
It must not be your home directory or a directory that contains it. Without a
usable value the program prints the reason, exits with status 2 and creates no
files.

- On Linux and macOS the program uses that directory as `HOME`. A `HOME` or
  `XDG_*` directory that already lies inside it is kept. An `XDG_*` directory
  outside it is refused, and so is a symbolic link that leads outside it.
- On Windows the engine's user directories are placed directly below it.
- `--version`, `--help` and `--gtest_list_tests` need no profile and create no
  files.

CTest and `tools/ci/run_gtest_batches.py` set the variable themselves. CTest
uses `test-profile` in the build directory.

Cases that need the original Heroes III files look for them in the isolated
profile, not in your own. On Linux, link the directory before the run:

```sh
mkdir -p "$profile/.local/share/vcmi"
ln -s /absolute/path/to/Data "$profile/.local/share/vcmi/Data"
```

## Adding a test program

Build it from `test/main.cpp` when it loads the library, and add it to the list
at the end of `test/CMakeLists.txt` so that CTest gives it a profile. A tool
with its own `main` calls `profileIsolation::refusal()` from
`test/ProfileIsolation.h` before it loads the library, as the tools in
`tools/native` do.

`tools/tests/test_profile_isolation.py` checks the rule. Set
`NH_NATIVE_TEST_BINARY` to the absolute path of the built program to include the
checks that run it.
