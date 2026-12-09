# Building VCMI on Windows

VCMI supports two Windows build environments:

| Build environment | Dependency manager |
| --- | --- |
| [**Visual Studio / MSVC**](#visual-studio-and-conan-recommended) | **Conan 2 — recommended and used by CI** |
| [MSYS2 / MinGW](#msys2-and-mingw-alternative) | MSYS2 packages |

This guide focuses on generating a Visual Studio solution and then building VCMI from the IDE. Command-line builds are also available for automation.

If you only want to install and play VCMI, see the [Windows installation guide](../players/Installation_Windows.md) instead.

## Supported Windows and Visual Studio versions

VCMI supports Visual Studio 2019 and newer, including Visual Studio 2022 and Visual Studio 2026.

For x86 and x64 builds, choose the compiler toolset according to the oldest Windows version that must run the resulting build:

- **Windows 7 SP1, Windows 8, or Windows 8.1:** use **MSVC v142 - VS 2019 C++ x64/x86 build tools** and the Conan option `-o "&:target_pre_windows10=True"`.
- **Windows 10 or Windows 11 only:** the latest MSVC toolset installed with Visual Studio may be used; omit `target_pre_windows10`.
- **Windows ARM64:** use the current ARM64 toolset. ARM64 builds target Windows 10 or newer.

Visual Studio 2019 itself can run on Windows 7 SP1 and Windows 8.1. Newer Visual Studio versions require a newer Windows host, but can install the v142 toolset and use it to produce pre-Windows 10 compatible VCMI builds. VCMI CI uses this approach with Visual Studio 2026.

> [!TIP]
> If you are unsure which configuration to use, follow the x64 Debug examples with v142 and `target_pre_windows10=True`. This is the most compatible local development setup.

## Visual Studio and Conan (recommended)

### 1. Install the required tools

Open **Visual Studio Installer**, select the **Desktop development with C++** workload, and verify these individual components:

- **MSVC compiler and Windows SDK**
- **MSVC v142 - VS 2019 C++ x64/x86 build tools** when targeting Windows 7, 8, or 8.1
- **C++ CMake tools for Windows**
- **Git for Windows**

Visual Studio Installer can install both CMake and Git. Their standalone installers are also supported:

- [Git for Windows](https://git-scm.com/download/win)
- [CMake](https://cmake.org/download/) - enable **Add CMake to the system PATH** during installation.

Also install [Python 3](https://www.python.org/downloads/windows/) and enable **Add Python to PATH** during installation.

Install Conan 2 through Python:

```batchfile
python -m pip install --upgrade conan
```

Open an **elevated Command Prompt** by selecting **Run as administrator**. Use it for the setup and CMake commands in this guide.

Verify the tools before continuing:

```batchfile
git --version
python --version
conan --version
cmake --version
```

> [!IMPORTANT]
> `conan --version` must report Conan 2.x.

### 2. Install a compiler cache (strongly recommended)

A compiler cache considerably reduces rebuild times. For the Visual Studio solution workflow in this guide, install [ccache](https://github.com/ccache/ccache/releases). VCMI's CMake configuration creates the compiler shim required by the Visual Studio generator.

Download and extract `ccache.exe`. Then either:

- place it in a permanent directory and add that directory to the system `PATH`; or
- copy it to `%WinDir%\System32`, which keeps it permanently available on `PATH`.

Open a new Command Prompt and verify the installation:

```batchfile
ccache --version
```

Enable it when generating the Visual Studio solution by passing `-D ENABLE_CCACHE=ON` to CMake.

> [!TIP]
> VCMI also supports [sccache](https://github.com/mozilla/sccache/releases) and uses it in Windows CI with the Ninja generator. Its executable can likewise be added to `PATH` or copied to `%WinDir%\System32`. For the Visual Studio generator documented here, use ccache and do not make sccache available on `PATH`, because VCMI prefers sccache when both are found.

### 3. Clone VCMI

Use a short, writable path containing only ASCII characters. Avoid protected directories such as `C:\Program Files`.

The Conan and CMake commands in this guide **must be run from the VCMI source root**: the directory containing `CMakeLists.txt`, `conanfile.py`, and the `dependencies` submodule. This guide uses `C:\VCMI`.

```batchfile
cd /d C:\
git clone --recursive https://github.com/vcmi/vcmi.git VCMI
cd /d C:\VCMI
```

If VCMI was cloned without submodules, initialize them before continuing:

```batchfile
git submodule update --init --recursive
```

> [!IMPORTANT]
> Before running any later Conan or CMake command, confirm that the prompt is in `C:\VCMI` or your chosen VCMI source root.

### 4. Restore the prebuilt dependencies

Download the dependency archive matching both the VCMI branch/release and target architecture from the [vcmi-dependencies releases page](https://github.com/vcmi/vcmi-dependencies/releases):

- `dependencies-windows-x64.txz` for 64-bit x86 Windows
- `dependencies-windows-x86.txz` for 32-bit x86 Windows
- `dependencies-windows-arm64.txz` for Windows on ARM

Use the pre-release dependency archive for VCMI's current development branch and the corresponding release archive for a released VCMI version.

For example, restore x64 dependencies from the VCMI source root:

```batchfile
cd /d C:\VCMI
conan profile detect
conan cache restore "%USERPROFILE%\Downloads\dependencies-windows-x64.txz"
```

### 5. Generate the Conan toolchain

#### Choosing `compiler.version`

Conan's `compiler.version` is an MSVC binary-compatibility version, not the Visual Studio year or the `v142` toolset number. It is derived from the beginning of the compiler's `19.xx` version number. Common values are:

| Conan `compiler.version` | MSVC compiler version | Visual Studio toolset |
| --- | --- | --- |
| `192` | 19.2x | Visual Studio 2019, v142 |
| `193` | 19.3x | Visual Studio 2022, v143 |
| `194` | 19.4x | Visual Studio 2022 17.10 and newer, v143 |
| `195` | 19.5x | Visual Studio 2026, v145 |

For example, compiler version `19.29` uses Conan value `192`. Conan uses these shortened values to identify compatible binary packages without tying them to a specific compiler patch release. See the official [Conan reference](https://docs.conan.io/2/reference/config_files/settings.html#msvc) and [CMake MSVC version table](https://cmake.org/cmake/help/latest/variable/MSVC_VERSION.html) for the complete mappings.

To find the compiler version detected on your system, run `conan profile detect`, then inspect the generated profile:

```batchfile
conan profile detect
type "%USERPROFILE%\.conan2\profiles\default"
```

Look for these lines:

```text
compiler=msvc
compiler.version=192
```

You can also run `cl` from a Visual Studio Developer Command Prompt and map its displayed `19.xx` version using the table above. The `compiler.version` passed to `conan install` must match the toolset selected when generating the Visual Studio solution.

> [!TIP]
> The VCMI prebuilt x86 and x64 dependencies use `compiler.version=192` and the v142 toolset for compatibility with Windows versions before Windows 10. Keep `192` unless you intentionally want to use a newer compiler and are prepared to build missing dependencies locally.

The examples below generate Debug dependencies in `conan-msvc`. Most developers should use the first command.

#### x64 Debug, compatible with Windows 7 and newer

```batchfile
cd /d C:\VCMI
conan install . ^
  --output-folder=conan-msvc ^
  --build=never ^
  --profile=dependencies\conan_profiles\msvc-x64 ^
  -s "&:compiler.version=192" ^
  -s "&:build_type=Debug" ^
  -o "&:target_pre_windows10=True"
```

#### x86 Debug, compatible with Windows 7 and newer

```batchfile
cd /d C:\VCMI
conan install . ^
  --output-folder=conan-msvc ^
  --build=never ^
  --profile=dependencies\conan_profiles\msvc-x86 ^
  -s "&:compiler.version=192" ^
  -s "&:build_type=Debug" ^
  -o "&:target_pre_windows10=True"
```

#### ARM64 Debug

```batchfile
cd /d C:\VCMI
conan install . ^
  --output-folder=conan-msvc ^
  --build=never ^
  --profile=dependencies\conan_profiles\msvc-arm64 ^
  -s "&:build_type=Debug" ^
  -o "&:lua_lib=lua"
```

> [!TIP]
> To target only Windows 10 and Windows 11 with a newer MSVC toolset, replace `192` with that compiler's Conan version and omit `-o "&:target_pre_windows10=True"`. Check `%USERPROFILE%\.conan2\profiles\default` after `conan profile detect` for the detected compiler version. If no matching prebuilt dependency exists, use `--build=missing`.

If a compatible prebuilt dependency is unavailable, replace `--build=never` with `--build=missing` to build missing packages locally. This is much slower and may require additional tools.

### 6. Generate the Visual Studio solution

Run the command matching the installed Visual Studio version. These examples generate an x64 solution with compiler caching enabled.

#### Visual Studio 2019

```batchfile
cd /d C:\VCMI
cmake -S . -B build -G "Visual Studio 16 2019" -A x64 --toolchain conan-msvc\conan_toolchain.cmake -D ENABLE_CCACHE=ON
```

#### Visual Studio 2022

```batchfile
cd /d C:\VCMI
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -T v142 --toolchain conan-msvc\conan_toolchain.cmake -D ENABLE_CCACHE=ON
```

#### Visual Studio 2026

```batchfile
cd /d C:\VCMI
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -T v142 --toolchain conan-msvc\conan_toolchain.cmake -D ENABLE_CCACHE=ON
```

- For x86, replace `-A x64` with `-A Win32`.
- For ARM64, use `-A ARM64`, omit `-T v142`, and use the ARM64 Conan toolchain generated above.
- When targeting only Windows 10 and Windows 11 with the latest compiler, omit `-T v142`.

The generated solution is `build\VCMI.sln`.

### 7. Build in Visual Studio

1. Open `build\VCMI.sln`.
2. Select the **Debug** configuration and the intended platform.
3. In Solution Explorer, build `ALL_BUILD` or an individual target.
4. Find the compiled programs in `build\bin\Debug`.

> [!TIP]
> `RelWithDebInfo` enables optimizations while retaining debug information and is useful for performance-sensitive debugging. Rerun `conan install` with `-s "&:build_type=RelWithDebInfo"`, select **RelWithDebInfo** in Visual Studio, and ensure the Conan build type and Visual Studio configuration match.

#### Optional: build from Command Prompt

For automation or a quick full build, the generated solution can also be built without opening Visual Studio:

```batchfile
cd /d C:\VCMI
cmake --build build --config Debug
```

#### New Horizons CI targets with Ninja

After preparing dependencies and the compiler environment, CI and local Windows
Ninja builds share these configure and build operations:

```batchfile
python tools/ci/build_windows_client.py configure
python tools/ci/build_windows_client.py build --build-root build/new-horizons-windows-x64
```

`configure` uses the existing `new-horizons-windows-x64` preset and the sccache,
regression-target and compile-database flags used by the
[Windows workflow](../../.github/workflows/new-horizons-windows.yml). `build` compiles
the BattleAI guard objects first, then builds the client and its companion targets.
Both stages use four jobs by default. `--jobs` accepts integers from 1 through 10.
Set the manual workflow input `build_jobs=6` to compare six jobs against the
four-job configuration on the same revision. Dependency preparation and the early bootstrap smoke keep their
existing four-job limits. Ninja response files are
retained with `-d keeprsp`. Dependency preparation, installation, packaging and
runtime checks remain separate steps.

For a release tag, set the dispatch input `release_channel` to `beta` for a
GitHub prerelease or `stable` for an ordinary release; a tag build without it
fails before compiling. The package records it as `release_channel` in
`BUILD-IDENTITY.json`, and the launcher opens a beta package on the Beta track
with separate saves.

The workflow dispatch input `use_precompiled_headers` defaults to `true`. Set it to
`false` to configure the normal build with `ENABLE_PCH=OFF`: sccache 0.10 can cache
ordinary MSVC object compilations without PCH. A cold build may be slower; this
option provides no full-build speed guarantee. The shared `configure` command also
defaults to PCH on; select `--use-precompiled-headers OFF` explicitly to use that route.
The `build` command retains the tree's configured PCH setting. Set
`skip_pch_cache_save=true` to test skipping cache upload with PCH enabled.

To measure a cold and warm compiler cache pair, dispatch a full Windows build with
`preflight_only=false`, `use_precompiled_headers=false`, and
`pch_off_cache_seed=cold`. After it passes packaging and saves the compiler
cache, dispatch the same commit with `pch_off_cache_seed` set to the successful
cold run's numeric ID. The warm build requires the exact cache key for that
commit and run ID. Each run uses a fresh build directory.

The `Windows-compile-diagnostics` artifact records the build wall time, cache
keys and sccache counters before and after compilation. It retains
`.ninja_log` when Ninja produced it, even on a failed build. Use individual
Ninja action durations for slow-action analysis. Each Ninja invocation has its
own clock, so action timestamps across the guard and client stages cannot be
used as one timeline.

On native Windows, diagnostics also sample host physical memory and committed
memory every 0.5 seconds during the compiler stages. The report includes total
and available physical bytes, sampled peaks, sample failures and missed
intervals. These host measurements include sccache children and unrelated
processes, so the reported peaks are sampled lower bounds for total host use.
The sampler reads current commit usage through the Windows memory API and
excludes the since-boot commit peak. Sampling requires native Windows.
[GetPerformanceInfo](https://learn.microsoft.com/en-us/windows/win32/api/psapi/nf-psapi-getperformanceinfo).

For a Wine host, configure the licensed MSVC/SDK tools and wrappers externally,
then use `build --build-root` for that configured tree and select the host's CMake
executable with `--cmake`. The helper inherits that
environment unchanged. Keep proprietary tools and SDK files outside distribution
artifacts. This helper uses Ninja options; Visual Studio solution builds above
continue to use their own command.

#### Windows test workflow

The [Windows test workflow](../../.github/workflows/new-horizons-windows-tests.yml)
compiles and runs tests with MSVC. Some undefined behaviour passes on Linux but
fails with MSVC, for example reading a destroyed `std::string` through a
`std::string_view`. It runs on pushes to `beta` that change code, tests, CMake
or configuration, and it can also be dispatched manually. It has its own
concurrency group: a running build finishes, and a newer push replaces the run
still waiting behind it. It never waits for or blocks the release build.

The build is Debug with the v142 toolset, the debug CRT and checked iterators
(`_ITERATOR_DEBUG_LEVEL=2`), plus `/RTC1`. Checked iterators change the layout
of standard containers. For this reason, Boost and oneTBB are rebuilt as Debug
from the restored Conan recipes, and the C libraries keep their prebuilt Release
binaries. `tools/ci/conan_stable_deploy.py` deploys these rebuilt packages to
fixed folders. Otherwise every rebuild or archive restore moves their headers
to a new Conan folder, every preprocessed path changes, and sccache misses
every translation unit.

The build turns off PCH, which sccache cannot cache. Instead,
`ENABLE_NH_TEST_UNITY_BUILD` batches `vcmitest`, the server archive and
Nullkiller2 into Unity objects. Only this workflow sets that option. Release
builds do not use it. Each source joins one of a fixed number of groups, chosen
by a hash of its path. Adding or removing a test therefore changes only its own
group's object, and the cache keeps every other object. Some sources cannot share
an object with others: they define the same file-private name twice, or a
namespace-scope `using namespace` makes a later name ambiguous. These sources are
listed in `cmake_modules/NewHorizonsTestUnityStandalone.cmake`.
`tools/ci/unity_private_names.py` reports the first kind from a build directory
configured with the option, and the second when a project header the source
includes declares the namespace. This workflow runs it after its tests; MSVC
reports the rest, such as directives for `std` or Boost.

The compiler cache and the rebuilt Debug packages pass from run to run as the
`nh-windows-test-cache-v1` artifact, not as Actions caches. Actions caches are
scoped to a branch, so the short-lived `ci/` check branches could never read
beta's cache. `tools/ci/windows_test_cache.py` chooses which earlier runs to
restore. It prefers a run of the same commit. Otherwise it restores the newest
beta run and, on `ci/<name>-<sha>`, the newest earlier `ci/<name>-` run. If
neither exists, it restores the newest run of any branch.
After the build it removes the entries that this run did not use, so each
artifact holds one current object set of about 2 GB. The artifact is uploaded
even when a test fails.

The job runs `ctest -L nh-pure` and a short list of other standalone checks
that need no game data. It then compiles `vcmitest`, lists its cases and runs
them. The original Heroes III files are not available in CI, so cases that need
the game library skip themselves, as described in
[Building on Linux](Building_Linux.md). `tools/ci/run_gtest_batches.py` runs
the cases in suite batches. A debug-CRT assertion or a crash ends the process,
so the case that was running is reported as crashed and its batch resumes after
it. The job summary counts the passed, failed, skipped and crashed cases and
lists every case that did not pass. The `Windows-test-logs` artifact keeps the
CTest logs, JUnit files, the `vcmitest` log, the case list and `.ninja_log`.

The same build and tests can also run on Linux before a push, using Microsoft's
compiler under Wine through [msvc-wine](https://github.com/mstorsjo/msvc-wine).
Install the v142 toolset (`--msvc-version 14.29`, which accepts the Build Tools
license) and a Windows SDK under `$HOME`, with a dedicated Wine prefix. Run this
workflow's Conan and CMake commands on Linux. Add a host-profile overlay that
points `tools.build:compiler_executables` at the msvc-wine `cl`. Set
`CMAKE_CROSSCOMPILING_EMULATOR` to a headless `wine` script that sets both SDL
drivers to `dummy` and puts the dependency DLLs and the MSVC debug runtime in
`WINEPATH`. Without `winbind`, dependency builds need `/Z7` instead of `/Zi`.
Compile errors match CI, but a test pass under Wine does not replace the Windows
run.

## Updating an existing checkout

For normal day-to-day updates, keep the Conan cache and existing solution:

```batchfile
cd /d C:\VCMI
git pull
git submodule update --init --recursive
conan install . ^
  --output-folder=conan-msvc ^
  --build=never ^
  --profile=dependencies\conan_profiles\msvc-x64 ^
  -s "&:compiler.version=192" ^
  -s "&:build_type=Debug" ^
  -o "&:target_pre_windows10=True"
cmake -S . -B build -G "Visual Studio 16 2019" -A x64 --toolchain conan-msvc\conan_toolchain.cmake -D ENABLE_CCACHE=ON
```

Reopen `build\VCMI.sln` and continue building in Visual Studio. If dependencies changed, download and restore the matching dependency archive before running `conan install`.

## Run VCMI

VCMI requires data files from an installed copy of Heroes of Might and Magic III. Copy the `Data`, `Maps`, and `Mp3` directories to:

```text
%USERPROFILE%\Documents\My Games\vcmi\
```

Then run `build\bin\Debug\VCMI_launcher.exe`, or the launcher from the matching build configuration.

## Troubleshooting MSVC builds

### Conan cannot find a compatible binary package

Confirm that the restored dependency archive matches the VCMI branch, target architecture, compiler settings, and build type. If no compatible prebuilt package exists, use `--build=missing` instead of `--build=never`.

### CMake cannot find v142

Open Visual Studio Installer, modify the installed Visual Studio version, and add **MSVC v142 - VS 2019 C++ x64/x86 build tools**. Newer Visual Studio installations do not necessarily include v142 by default.

### Compiler cache is not used

Confirm that `ccache --version` works in the same Command Prompt used to configure VCMI. Delete `build`, then rerun CMake with `-D ENABLE_CCACHE=ON`. During configuration, CMake should report that the ccache compiler launcher is enabled.

### Build succeeds, but starting a game fails

Confirm that the original Heroes III `Data`, `Maps`, and `Mp3` directories exist in `%USERPROFILE%\Documents\My Games\vcmi\`.

For additional Conan options and platform details, see [Conan dependencies](Conan.md). For general CMake options, see [CMake options](CMake.md).

## MSYS2 and MinGW (alternative)

Use this setup only if you specifically need a MinGW build. It does not use Conan. Do not mix commands or packages between MSYS2 environments.

1. Install [MSYS2](https://www.msys2.org/).
2. Open **MSYS2 UCRT64** and confirm that `echo $MSYSTEM` prints `UCRT64`.
3. Update MSYS2 with `pacman -Syu`. If requested, close the terminal, reopen **MSYS2 UCRT64**, and run it again.
4. Install the compiler, build tools, and dependencies:

   ```sh
   pacman -S --needed \
     git \
     mingw-w64-ucrt-x86_64-cmake \
     mingw-w64-ucrt-x86_64-gcc \
     mingw-w64-ucrt-x86_64-ninja \
     mingw-w64-ucrt-x86_64-ccache \
     mingw-w64-ucrt-x86_64-boost \
     mingw-w64-ucrt-x86_64-zlib \
     mingw-w64-ucrt-x86_64-minizip \
     mingw-w64-ucrt-x86_64-ffmpeg \
     mingw-w64-ucrt-x86_64-SDL2 \
     mingw-w64-ucrt-x86_64-SDL2_image \
     mingw-w64-ucrt-x86_64-SDL2_mixer \
     mingw-w64-ucrt-x86_64-SDL2_ttf \
     mingw-w64-ucrt-x86_64-qt5-static \
     mingw-w64-ucrt-x86_64-tbb \
     mingw-w64-ucrt-x86_64-luajit \
     mingw-w64-ucrt-x86_64-xz \
     mingw-w64-ucrt-x86_64-sqlite3 \
     mingw-w64-ucrt-x86_64-libsquish \
     mingw-w64-ucrt-x86_64-fmt \
     mingw-w64-ucrt-x86_64-libiconv \
     mingw-w64-ucrt-x86_64-onnx \
     mingw-w64-ucrt-x86_64-onnxruntime
   ```

5. Clone and build VCMI from the UCRT64 shell:

   ```sh
   cd /c
   git clone --recursive https://github.com/vcmi/vcmi.git VCMI
   cd VCMI
   cmake --preset windows-mingw-release
   cmake --build --preset windows-mingw-release
   ```

> [!TIP]
> The installed MSYS2 ccache package can be enabled by adding `-D ENABLE_CCACHE=ON` to the configure command.

## Legacy vcpkg builds

VCMI switched from vcpkg to Conan in version 1.7. The old vcpkg integration is unsupported. Use Conan for Visual Studio builds or MSYS2 packages for MinGW builds.
