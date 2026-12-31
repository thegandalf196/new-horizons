# Building VCMI for Linux

- Current baseline requirement for building is Ubuntu 22.04 or later
- Supported C++ compilers for UNIX-like systems are GCC 10+ and Clang 13+

Older distributions and compilers might work, but they aren't tested by Github CI (Actions)

## Installing dependencies

### Prerequisites

To compile, the following packages (and their development counterparts) are needed to build:

- CMake
- SDL2 with devel packages: mixer, image, ttf
  - alternatively SDL3: if SDL3, SDL3_image, SDL3_mixer and SDL3_ttf are all installed, the SDL3 backend is used automatically (override with `-D ENABLE_SDL3=ON/OFF`). Few distributions package them yet, so this usually means compiling SDL3 yourself.
- minizip or minizip-ng
- zlib and zlib-devel
- Boost C++ libraries: `date-time`, `iostreams`, `filesystem`, `program-options`
- Recommended, if you want to build launcher or map editor: Qt (widget and network modules)
- Recommended, FFmpeg libraries, if you want to watch in-game videos: `libavformat` and `libswscale`. Their name could be `libavformat-devel` and `libswscale-devel`, or `ffmpeg-libs-devel` or similar names.
- Optional to speed up recompilation: `Ccache`

Game rules are [native C++](Native_Rules.md); no build requires Lua.

### On Debian-based systems (e.g. Ubuntu)

Install these packages on Ubuntu and Debian.

```sh
sudo apt-get install cmake g++ clang libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev libsdl2-mixer-dev zlib1g-dev libavformat-dev libswscale-dev libboost-dev libboost-filesystem-dev libboost-program-options-dev libboost-date-time-dev libboost-iostreams-dev qt6-base-dev qt6-base-dev-tools qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools qt6-svg-dev libtbb-dev liblzma-dev libsqlite3-dev libminizip-dev libsquish-dev libcurl4-openssl-dev ninja-build ccache
```

Alternatively if you have VCMI installed from repository or PPA you can use:

```sh
sudo apt-get build-dep vcmi
```

### On RPM-based distributions (e.g. Fedora)

```sh
sudo yum install cmake gcc-c++ SDL2-devel SDL2_image-devel SDL2_ttf-devel SDL2_mixer-devel boost boost-devel boost-filesystem boost-system boost-thread boost-program-options boost-locale boost-iostreams zlib-devel ffmpeg-free-devel qt5-qtbase-devel qt5-qtsvg-devel qt5-qttools-devel tbb-devel xz-devel sqlite-devel minizip-devel libsquish-devel ccache
```

### On Arch-based distributions

On Arch-based distributions, there is a development package available for VCMI on the AUR.

It can be found at <https://aur.archlinux.org/packages/vcmi-git/>

Information about building packages from the Arch User Repository (AUR) can be found at the Arch wiki.

### On NixOS or Nix

On NixOS or any system with nix available, [it is recommended](https://nixos.wiki/wiki/C) to use nix-shell. Create a shell.nix file with the following content:

```nix
with import <nixpkgs> {};
stdenv.mkDerivation {
  name = "build";
  nativeBuildInputs = [ cmake ];
  buildInputs = [
    cmake clang clang-tools llvm ccache ninja
    boost zlib minizip xz
    SDL2 SDL2_ttf SDL2_net SDL2_image SDL2_sound SDL2_mixer SDL2_gfx
    ffmpeg tbb vulkan-headers libxkbcommon
    qt6.full
  ];
}
```

And put it into build directory. Then run `nix-shell` before running any build commands.

## Getting the sources

We recommend the following directory structure:

```text
.
├── vcmi -> contains sources and is under git control
└── build -> contains build output, makefiles, object files,...
```

You can get the latest source code with:

`git clone -b develop --recursive https://github.com/vcmi/vcmi.git`

## Compilation

### New Horizons focused state checks

The `new-horizons-linux-test` configure preset enables test development. Its
matching build and test presets select the reviewed standalone state
checks, without original game data, a display, a user profile or private design
files. Install the public development dependencies above and initialize the
pinned test framework with `git submodule update --init test/googletest`, then:

```sh
cmake --preset new-horizons-linux-test -DPython3_EXECUTABLE="$NH_PYTHON"
cmake --build --preset new-horizons-linux-test
ctest --preset new-horizons-linux-test
```

Set `NH_PYTHON` to the environment's verified absolute Python interpreter.
The build preset limits compilation to ten jobs. The test preset selects
`nh-pure`, runs serially and rejects empty discovery. The repository-contracts
workflow keeps source checks automatic. Its native compilation runs only on an
explicit manual dispatch with `run_native_checks` enabled for release preparation;
that job also compares actual CTest discovery with `tools/ci/test_inventory.json`.
Build and test locally between releases; a non-release remote compilation needs
the project owner's direction.
The inventory distinguishes lexical declarations and CMake references from
configured discovery and executed results; neither source presence nor a managed
test's skip establishes acceptance.

When updating a copied source tree used by an incremental build, changed inputs
must receive fresh modification times. Preserving older timestamps can make
Ninja reuse objects built from different content. Source checksums and a zero
build exit code alone do not prove that those objects were rebuilt. If this has
occurred, invalidate the complete affected object and precompiled-header
dependency closure, including its consumers, or clean the affected target graphs
before rebuilding. Preserve compiler-command evidence and compare expected test
declarations with actual binary discovery before executing the acceptance suite.

`new-horizons-linux-native-tests` builds `vcmitest` separately. Running native
gameplay tests still requires an [isolated profile](Testing.md) and original
resources. Without the original Heroes III files, the test bootstrap does not
load the game library. Cases that need it are then reported as skipped, and the
other cases still run. A suite whose fixture needs the library declares
`static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }`. A single
case starts with `VCMI_TEST_REQUIRE_ORIGINAL_DATA();`. A plain `TEST` suite can
use the `vcmiTestData::OriginalDataTest` fixture. These are declared in
`test/OriginalDataRequirement.h`. Set `NH_TEST_REQUIRE_ORIGINAL_DATA=1` to make
a missing data directory fail instead. Enabling test compilation does not authorize graphical launches,
fixture exports or access to the ordinary player profile. The focused preset is
not a full engine build, rendered test or platform acceptance campaign.

A test-target build may execute the test binary for GoogleTest discovery. For
an explicitly compile-only route, configure discovery as `PRE_TEST` and inspect
the generated target commands to confirm execution is deferred; a test filter
does not bypass full-library startup or its resource requirements. The ordinary
TEST bootstrap mounts test data and activates `vcmi-test` independently of the
preset's mod list. A normal-player bootstrap witness must use the ordinary
library preset and verify the actual active/registered scopes; TEST startup is
not a substitute. Fixture exports and original-data use remain separate gates.

A detached native-test resource view must preserve `test/testdata/` beneath its
runtime working directory. TEST initialization mounts that physical directory
as `MODS/`; placing `vcmi-test` directly at the resource root is not equivalent,
even when its payload hashes match. GoogleTest discovery alone does not exercise
global test-environment initialization or prove that this mount works.

Native startup also validates original music resources when audio is disabled.
Provide the original installation's `Mp3` directory alongside its `Data`
archives through the isolated resource view. Keep original inputs read-only and
verify them before and after the run. Dummy audio prevents playback; it does not
replace the music files required for content validation.

The opt-in `NewHorizonsTravelRoundTripAITest` exercises a production save/load
midway through a paid Water Walk crossing, followed by AI landing and next-day
renewal. Run its exact filter
`NewHorizonsTravelRoundTripAITest.PaidWaterWalkRestoredMidCrossingLandsThenRenewsOnlyNextDay`
alone in the isolated TEST environment described above. Set
`NH_TEST_WATER_WALK_ROUNDTRIP=1`,
`NH_TEST_WATER_WALK_ROUNDTRIP_SOURCE_ROOT` to the checkout,
`NH_TEST_WATER_WALK_ROUNDTRIP_PRIVATE_ROOT` to a fresh private case directory,
and `NH_TEST_WATER_WALK_ROUNDTRIP_SAVE_ROOT` to its actual save mount
(`$XDG_DATA_HOME/new-horizons/Saves` on Linux). Use absolute, normalized,
non-symlink paths. The case directory must contain the disposable cache and
saves, but must not overlap the checkout, executable or resource working
directory. Allow a bounded save below 64 MiB; existing outputs are rejected.
Without the opt-in bindings this case skips, which is not acceptance. Run
`NewHorizonsTravelLandingAITest.*` separately for the adjacent landing controls.
Neither suite establishes rendered travel or native Windows acceptance.

### Hosted build of a work branch

The `New Horizons Linux build` workflow compiles the game and `vcmitest` on a
standard GitHub runner, for `beta` and for every pushed `ci/<name>` branch. Use it
when a branch only has to be compiled and your own processor has better work,
such as headless games. Build locally for short edit-and-compile cycles, for
uncommitted changes, and for a measured comparison with another local build.

The job runs in an Ubuntu 26.04 container and uses the options of an ordinary
local build: Release at `-O1`, precompiled headers, Unity build, no launcher or
editor. SDL3 comes from the sources pinned in `tools/ci/build_linux_sdl3.sh`.
The binaries need the same Ubuntu release with the runtime libraries installed.

Games and tests that need the original Heroes III files stay on your machine.
Those files must never be uploaded, cached or added to a workflow. Fetch the
finished build into a directory outside every checkout:

```sh
python3 tools/ci/fetch_hosted_linux_build.py ci/my-change --output "$HOSTED_BUILDS"
```

The tool needs the signed-in GitHub CLI. It takes only a successful run of
exactly that commit. It checks every file against the build's manifest, checks
that `ldd` resolves each library here, and freezes the game into a private
[snapshot](../../tools/ci/LINUX_PLAYABLE_SNAPSHOT.md) without selecting it. The
last line printed gives the snapshot's store, candidate and commit. `bin/` in the
same directory has the layout of a local build's `bin/`, including `vcmitest`.
Fetch with the tool of the checkout you built if its artwork differs.

Builds are kept for seven days. The compiler cache passes from run to run as an
artifact: a branch starts from its own newest run, otherwise from `beta`'s.

### Archiving the desktop launcher package

Build the release with a system install prefix such as `/usr`. Use `DESTDIR`
to stage the install into a writable directory. CMake embeds the configured
installation directories in `libvcmi.so`, so a home-directory install prefix
cannot pass the public binary privacy check.

Stage the Linux x64 player package with `tools/ci/stage_linux_client.py` using its audited Linux candidate, matching source archives
and packaging revision. Official player staging includes the desktop launcher
and updater by default; `--legacy-core-only` is reserved for explicit legacy
diagnostics. `--release-channel stable|beta` records the release track the
launcher opens the package on (`beta` for a GitHub prerelease); official
release archives require it. The front end uses the distribution's Python 3 and
GTK 4 bindings (`python3-gi` and `gir1.2-gtk-4.0` on Ubuntu). Run
`tools/ci/archive_linux_player_release.py --stage
STAGE/New-Horizons-Linux-x64 --output-dir OUTPUT` with the verified Python
interpreter. Alternatively pass `--release-archive-dir OUTPUT` to the stager to run the same
verified archive producer in the official packaging lane. The stage remains intact.
The archive name contains the source
revision prefix, and the command prints its SHA-256.

Attach the Linux archive to the matching public release alongside its
corresponding source archives. The updater uses GitHub's asset digest and verifies the
inner inventory before selecting a new runtime. The player updater's
installation-local state is separate from developer playable snapshots.

For ordinary hero Luck/Morale presentation inputs, select
`NewHorizonsHeroPositiveCueFixtureExportTest.ExportOrdinaryProgressionAdventureSave`
alone, with `NH_EXPORT_HERO_POSITIVE_CUE_ORDINARY_BOOTSTRAP=1` and the corresponding
`NH_EXPORT_HERO_POSITIVE_CUE_SOURCE_ROOT`, `NH_EXPORT_HERO_POSITIVE_CUE_PRIVATE_ROOT`
and `NH_EXPORT_HERO_POSITIVE_CUE_SAVE_ROOT` bindings. The same isolated path,
cache and save-output requirements apply. This explicit exporter uses the
ordinary shipping mod preset, not `vcmi-test`. Mixed exporter bindings are rejected.
It creates `hero-positive-cue-progression.vsgm1` only after a production save/load
check. Keep the output private and outside disposable build trees.

The fixture gives human Red canonical Daremyth and Vey starts, each with an
unvisited Experience quest and a nearby Archer encounter; Blue is AI-controlled.
Neither target perk is preselected. Ordinary level-up choices and natural combat
triggers must still be observed; a successful export does not verify those cues.
Savage neutrals may flee, in which case the ordinary pursuit choice is required.
The Python source checks live in `tools/tests/test_new_horizons_hero_positive_cue_export.py`.
Its optional `HeroPositiveCueBootstrapDenialTest` additionally requires an explicit
absolute `NH_NATIVE_TEST_BINARY`; it tests malformed invocations, not gameplay.

### Configuring Makefiles

```sh
mkdir build
cd build
cmake -S ../vcmi
```

> [!NOTE]
> The `../vcmi` is not a typo, it will place Makefiles into the build dir as the build dir is your working dir when calling CMake.

See [CMake](CMake.md) for a list of options

### Trigger build

```sh
cmake --build . -j8
```

(-j8 = compile with 8 threads, you can specify any value. )

This will generate `vcmiclient`, `vcmiserver`, `vcmilauncher` as well as .so libraries in the `build/bin/` directory.

## Packaging

### RPM package

The first step is to prepare a RPM build environment. On Fedora systems you can follow this guide: <http://fedoraproject.org/wiki/How_to_create_an_RPM_package#SPEC_file_overview>

1. Enable RPMFusion free repo to access to ffmpeg libs:

```sh
sudo dnf install https://download1.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm
```

> [!NOTE]
> The stock ffmpeg from Fedora repo is no good as it lacks a lots of codecs

2. Perform a git clone from a tagged branch for the right Fedora version from <https://github.com/rpmfusion/vcmi>; for example for Fedora 38: <pre>git clone -b f38 --single-branch https://github.com/rpmfusion/vcmi.git</pre>

3. Copy all files to ~/rpmbuild/SPECS with command: <pre>cp vcmi/*  ~/rpmbuild/SPECS</pre>

4. Fetch all sources by using spectool:

```sh
sudo dnf install rpmdevtools
spectool -g -R ~/rpmbuild/SPECS/vcmi.spec
```

5. Fetch all dependencies required to build the RPM:

```sh
sudo dnf install dnf-plugins-core
sudo dnf builddep ~/rpmbuild/SPECS/vcmi.spec
```

6. Go to ~/rpmbuild/SPECS and open terminal in this folder and type:

```sh
rpmbuild -ba ~/rpmbuild/SPECS/vcmi.spec
```

7. Generated RPM is in folder ~/rpmbuild/RPMS

If you want to package the generated RPM above for different processor architectures and operating systems you can use the tool mock.
Moreover, it is necessary to install mock-rpmfusion_free due to the packages ffmpeg-devel and ffmpeg-libs which aren't available in the standard RPM repositories(at least for Fedora). Go to ~/rpmbuild/SRPMS in terminal and type:

```sh
mock -r fedora-38-aarch64-rpmfusion_free path_to_source_RPM
mock -r fedora-38-x86_64-rpmfusion_free path_to_source_RPM
```

For other distributions that uses RPM, chances are there might be a spec file for VCMI. If there isn't, you can adapt the RPMFusion's file

Available root environments and their names are listed in /etc/mock.

### Debian/Ubuntu

1. Install debhelper and devscripts packages

2. Run dpkg-buildpackage command from vcmi source directory

```sh
sudo apt-get install debhelper devscripts
cd /path/to/source
dpkg-buildpackage
```

To generate packages for different architectures see "-a" flag of dpkg-buildpackage command
