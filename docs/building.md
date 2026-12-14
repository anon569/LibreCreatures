# Building and packaging

LibreCreatures is a Windows application. It builds as a 32-bit (x86)
program, the default and the reference build, or as a 64-bit (x64) program
([64-bit.md](64-bit.md)). The supported build is Visual Studio 2022 with the
MSVC, MFC and ATL components for the target architecture, driven by CMake
3.20 or newer.

## Build locally

Open a **Developer PowerShell for VS 2022** and run, for 32-bit:

```powershell
cmake -S . -B build/windows-msvc-x86 -G "Visual Studio 17 2022" -A Win32
cmake --build build/windows-msvc-x86 --config Release --parallel
```

or, for 64-bit:

```powershell
cmake -S . -B build/windows-msvc-x64 -G "Visual Studio 17 2022" -A x64 -DLC_ALLOW_X64=ON
cmake --build build/windows-msvc-x64 --config Release --parallel
```

Without `-DLC_ALLOW_X64=ON`, CMake stops when the target is not 32-bit.

The executable is `build/windows-msvc-<arch>/Release/Creatures.exe`. The
same build produces the kits and the `c1kitlib.dll` they share: `Hatchery.exe`,
`BiochemKit.exe`, `Owner's Kit.exe`, `Health Kit.exe`, `Science Kit.exe`,
`Breeder's Kit.exe`, `observation.exe`, `Injector.exe`, `Score Kit.exe`,
`Funeral Kit.exe`, and the new `Ecology Kit.exe`; see
[`src/kits/README.md`](../src/kits/README.md). (The Lab Kit in `src/kits/labkit`
is the test harness's kit, not for players; the CMake build does not make it.) Run a kit once on its own
to register it in the game's Tools menu. A 64-bit game uses 64-bit kits: the
two widths cannot share one folder, because each needs its own MFC and C
runtime DLLs.

On the `neorender` branch the build also links SDL3
(`third_party/SDL3/lib/x86` or `lib/x64`) and installs `SDL3.dll` and
`SDL3-LICENSE.txt` beside the executable.

Other CMake options: `-DLC_NATIVE_MODE=ON` compiles every switchable fix out
(the native game, for comparison tests). The default build reads
`librefixes.ini` and has the Options > LibreFixes window
(`LC_COMPAT_RUNTIME`).

The release build uses the shared MFC/CRT runtime. A machine that does not
already have the matching (x86 or x64) Visual C++ 2015-2022 and MFC
redistributable installed may need that Microsoft runtime before
`Creatures.exe` will start. The package does not bundle Microsoft runtime
DLLs.

To stage a redistributable package containing the executable, the kits, the
licence, README, public guide, and a corresponding-source notice:

```powershell
cmake --install build/windows-msvc-x86 --config Release --prefix dist/LibreCreatures
Compress-Archive -Path dist/LibreCreatures/* -DestinationPath dist/LibreCreatures-windows-x86.zip -Force
```

The repository also provides `scripts/build-release.ps1`, which performs those
steps, records the source commit in `SOURCE-CODE.txt`, and creates the ZIP in
one command. `-Arch x64` makes the 64-bit package
(`dist/LibreCreatures-windows-x64.zip`). Continuous integration calls that
script rather than maintaining a second build recipe.

## Portable tests

The unit tests in `tests/` and `src/kits/*/tests/` do not need Windows. They
cover code outside the platform layer, which builds with any C++20 compiler:

```sh
scripts/run-portable-tests.sh            # build/portable-tests by default
CXX=clang++ scripts/run-portable-tests.sh
CXXFLAGS="-fsanitize=address,undefined" scripts/run-portable-tests.sh
```

The script compiles the engine sources outside `src/c1/platform/` plus the
platform sources it lists as portable (add a new portable platform source
to that list), links each test in `tests/` against them, builds the kit
tests (a kit test that needs sources of its kit is listed with them in the
script's `kit_test_sources`), runs everything and exits non-zero if any
test fails. On Linux, AddressSanitizer's leak checker is on by default and
stays on: a test frees what it creates, so a leak fails it.

## Supplying game data

The package contains the engine, not the original game's content or the
launcher. For the supported installation procedure, first install a legally
obtained copy of Creatures 1 and LisDude's
[Creatures 1 Community Edition](https://lisdude.com/Creatures/Community/C1/).
On macOS or Linux, follow its platform instructions and use its Wine Helper
as directed. Back up your worlds and files before copying the LibreCreatures
package into the game installation, replacing files when prompted. Install
LibreCreatures after Community Edition so that its `Creatures.exe` is used.
Start the game through Community Edition's `Launcher.exe`, which manages
world selection, resource paths and kit registration.

Under Wine, the Community Edition launcher requires the Windows Documents
folder in the Wine prefix or wrapper to exist. If it reports "Failed to get
Documents path.", create that Documents folder and try again. This is a
limitation of the Community Edition launcher; a LibreCreatures launcher is
planned. The folder's location depends on the Wine setup and may be mapped
to a folder outside the prefix. Thanks to [@anon569](https://github.com/anon569)
for reporting and confirming this issue.

The game reads resource paths from the Windows registry when present.

When no registry settings exist, startup falls back to the process working
directory. A saved world opened directly can still provide its generated
resources beside the save:

```text
Creatures.exe             (from the LibreCreatures package)
World.sfc                 (optional starting world)
Images/                   (world-specific galleries and sprites)
Genetics/                 (world-specific genome files)
```

When a saved world is opened directly, its neighbouring `Images` and `Genetics`
directories are used for world-specific generated resources. The original
installation, registry settings, and game data remain the user's responsibility.

## GitHub Actions

`.github/workflows/windows-release.yml` runs on Windows:

- A push or a pull request builds that branch for x86 as a compile check. It does
  not package or publish anything.
- A version tag (`v*`) or a manual run builds both branches for both
  architectures with `scripts/build-release.ps1` and uploads four zips:
  `LibreCreatures-windows-x86.zip`, `LibreCreatures-windows-x64.zip`,
  `LibreCreatures-neorender-windows-x86.zip` and
  `LibreCreatures-neorender-windows-x64.zip`. A tag also creates a GitHub
  Release with the four zips attached.

`.github/workflows/portable-tests.yml` runs `scripts/run-portable-tests.sh`
on Linux for every push and pull request, with GCC, Clang, and GCC with the
address and undefined-behaviour sanitizers.

The Windows workflow is deliberately ordinary: checkout, configure with
CMake, build with MSVC, stage with `cmake --install`, and upload the
archives. A fork can reuse it without access to the research workspace or
any original game files.
