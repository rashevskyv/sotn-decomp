# Build a local release

Use Ubuntu 24.04 x86-64 with the toolchains in CMakePresets.README.md,
the dependencies from the Data Maker build scripts, and dkp on PATH.
Prepare the extracted discs, stage sources, and submodules before building.
Set DEVKITPRO, PSYZ_SDL_DIR, SOTN_ICON, SOTN_NRO_ICON, and SOTN_LANG_MEDIA
to absolute paths. Put the title art in disks/titlemenu or set
SOTN_TITLEMENU_ART. Set SOTN_CHARSEL_ART to the folder of the select screen
portraits (alucard.webp, richter.webp, maria_psp.png, maria_psx.png).
Set WINPYTHON and FRIBIDI_DLL as needed for Data Maker.

Run from the prepared checkout:

    tools/release/make_release.sh /absolute/path/outside/git

The game builds use -DSOTN_PUBLIC_BUILD=ON: no language HD packs and no castle
map pictures made from the disc are inside. Data Maker writes them for the
player.

The script takes the heavy build lock and builds with four jobs. It uses
build/release for incremental builds and reuses completed Data Maker
packages for the same clean source. Rerun the same command after a failure.
After verifying SHA256SUMS, you can delete build/release to reclaim space.

Each game archive includes the executable and the project licence. Extract
the chosen executable into the game folder with the files from Data Maker.
The self-tests sotn-check.nro (Switch 1) and sotn-check-switch2.nro are release
files of their own.
Both Switch NROs have distinct, versioned names and belong in
switch/sotn-native/ on the SD card.

Attach no movie files: they are not part of the release.

Before copying the release files to the output directory, the command checks
their contents and licences. It checks the embedded title atlas and the
platform icons, including the icon and version in each NRO. The Windows
and Linux binaries use the player's relative data/ directory.

The release command uses the existing Data Maker builders. Their archives
include the Spanish extraction helper, its runtime, and related licences.
