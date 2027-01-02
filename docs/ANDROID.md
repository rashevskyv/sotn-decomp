# Android

State: experimental. **It has been run on one Android handheld only.**

## Build

Needed: Android SDK (platform 35, build-tools 35.0.0), a JDK, CMake, Ninja, zip,
the tools the Linux build needs for code generation, and NDK r28c
(28.2.13676358, the version the vendored SDL3 builds with). No Gradle: its
download is not needed. `cargo` and `go` must be on `PATH`. A git worktree
without `tools/psyz/external/SDL` also needs `PSYZ_SDL_DIR`.

```sh
ANDROID_NDK_HOME=$HOME/android-sdk/ndk/28.2.13676358 \
SOTN_NRO_ICON=/path/to/icon.jpg tools/android/build_apk.sh
```

The result is `build/android/sotn.apk` (arm64-v8a, Android 7.0 or newer,
OpenGL ES 3). It is signed with a local debug key,
`~/.android/sotn-debug.keystore` (`SOTN_ANDROID_KEYSTORE` names another file).
The key is never in git.

## Game data

The app holds no game data. Make it with the Data Maker from your own disc, then
copy the `data` folder (and `lang`, `voice`, `music` if you use them) to

`Android/data/org.sotnnative.sotn/files/`

on the device, by USB from a PC or with `adb push`. Start the app once first:
it creates the folder. Without the data it shows where the files belong. Saves,
`sotn.ini` and `sotn.log` are in the same folder. Uninstalling the app deletes
all of it.

A build with your own disc files also writes `build/android/data`. Copy it over
the `data` folder on the device, after the Data Maker files:

```sh
adb push build/android/data /sdcard/Android/data/org.sotnnative.sotn/files/
```

Your `data` folder can lack some of these files, for example the Saturn
Richter's. Without them that content has no files.

Not tested: some Android versions may not let the app read files that
`adb push` wrote. If the app says the data is missing but the files are there,
check them with
`adb shell ls -l /sdcard/Android/data/org.sotnnative.sotn/files`, then copy the
folders by USB (MTP) instead.

## Controls

A gamepad works as on the PC. With no gamepad, touch buttons are on the screen:
a D-pad, the four face buttons (by position), L1, L2, R1, R2, and three small
buttons at the top: Select, Menu (the port menu) and Start. The back button or
gesture also opens and closes the port menu. A finger outside the buttons works
the port menu's lines and maps. Size and opacity: port menu, Controls.

Not there: vibration of the phone, a rewind button, editing the button layout,
an in-app data importer. The port menu's Restart saves and closes the app.

## Second screen

A handheld with two displays (for example AYN Thor) shows a panel on the other
display. At the top are the tabs and a strip with HP, MP, hearts and the map
percent. The prologue has the strip alone. Turn the panel off: port menu,
Image, Second screen (`second_screen`).

- **Map**: the castle near the hero, with the name of the area. Tap the button or
  the map to see the whole castle, and again to come back.
- **Hero**: what the Start menu shows, the worn items and the Pocket. Tap an item
  to read its description.
- **Moves**: Alucard's spells and weapon strikes. Tap a spell to cast it. The
  panel says why when it cannot. Richter and Maria see their move list.
- **Monsters**: shown once the bestiary is owned (`bestiary`). It opens on the
  last monster killed, with its numbers, drops and kill count.
- **Pocket** (Alucard only): tap an item to put it in the Pocket. Tap the item in
  the Pocket to empty it. The items are in a fixed order and keep their places:
  a used up one stays, greyed, until you leave the game.

Second screen items (`second_screen_items`) changes what a tap on an item does.
`pocket` (default) puts the item in the Pocket. `use` uses the item at once: the
tab is then Items and there is no Pocket. An item left in the Pocket goes back to
the bag.
A full bag (99 of the item) keeps it in the Pocket until there is room. While a
replay records or plays, every tap on a spell or an item says "Not now".

The system bars of that display stay, and the panel fits between them. Home or an
app opened from those bars can take the pad away. Touch the panel or the game to
get it back. A TV on a single-screen device also counts as a second display: turn
the panel off to mirror the game.

The built-in pad of an AYN handheld in its Nintendo layout is found by itself. If
it is not, set port menu, Controls, Pad layout (`pad_letters`) to Nintendo. Then
restart the app. If ThorCenter gives the pad the Xbox layout, set it to Xbox.

`SOTN_SECOND_DUMP=<file.ppm>` on Linux draws the panel with no window and writes
each page to a file when it changes. `second_screen_test.c` checks the panel.

## Without the NDK

`tools/android/build_apk.sh --no-native` checks the Java, the manifest and the
signing. On Linux, `SOTN_TOUCH=1` draws the touch buttons (the mouse is the
finger), `PSYZ_VIDEO_GLES=1` uses OpenGL ES, and the `touch_test` target checks
the touch logic.
