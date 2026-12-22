# Faithful Android edition

This checkout defaults to `XD_FAITHFUL_ONLY=ON` on Android. Launching the app opens the original game directly. On the first run, select your USA Pokémon XD disc image using Android's file picker. The app remembers it; if it is moved or access is revoked, the picker opens again. No disc or game assets are included.

The original title screen, New Game, Continue, memory-card saves, and in-game OPTIONS remain. SETTINGS is still available from the game's menus and the Android pause list. It contains display, sound, controller and touch preferences. Resolution, anti-aliasing, texture filtering, widescreen and frame presentation remain optional; the underlying gameplay settings stay at their Original values.

The launcher, custom New Game setup, mod loader, online menu entries, save states, cheats, photo mode, randomizers, alternate rules and added Pokémon are disabled in this edition. Existing Enhanced settings cannot turn gameplay enhancements back on. Original game code and shared support libraries are retained where required by the port.

The Picture page includes **Video size: Normal / Fit**, defaulting to Fit. Normal retains the original movie size and position. Fit scales each full-screen movie uniformly to the largest size that fits the active picture, with bars where needed and no cropping. Videos playing on surfaces inside the game keep their original dimensions.

The pause menu, touch-button settings, layout editor and touch notices use the same disc artwork and lettering as the in-game SETTINGS menu. Before the disc artwork is available, they use matching charcoal panels, silver frames and rounded controls. The pix-style app icon remains unchanged.

## Build

Build on a Linux host. Requirements: CMake 3.25+, Ninja, JDK 17+, Python with `libclang`, Android SDK platform 35 and build tools, NDK 27.2.12479018, and Rust with `rustup target add aarch64-linux-android`. Gradle 8.11.1 is downloaded by the wrapper. The build downloads the pinned upstream libraries, including Dawn and nod.

Clone recursively, put the `Pokemon-XD-Decomp` repository beside this checkout (see BUILDING.md), then run:

```sh
python3 tools/sync_decomp.py
ANDROID_HOME=/opt/android-sdk ./build_android.sh
```

For subsequent device updates, run `./install_android.sh`. It uses the preferred device recorded locally in `build/android-device.env` and resolves its current wireless ADB connection. Set `ANDROID_SERIAL` to explicitly select another device; it never falls back to an unrelated connected device.

The installable release APK is written to `dist/Pokemon-XD-faithful-arm64.apk`. It targets 64-bit ARM phones/tablets with Android 9 or newer. It uses a local development signing key; it cannot replace an upstream APK signed by another key. Public distribution should use your own signing configuration.

The package ID is `com.eckonet.pokemonxd`, labelled **Pokémon XD**. It installs alongside the upstream app and uses separate storage. It cannot automatically read the upstream app's private files.

To retain an existing playthrough, leave the upstream app installed. Use Android's Files app (or the upstream launcher's export tools) to copy/export the save files, then copy them into the faithful app's matching save folder. Copy rather than move, and keep the backup until Continue works. Original saves are `.gci` files, normally under `USA/Card A`; custom save slots may be elsewhere in the old data folder. The faithful app also exposes its files through Android's document provider.

Select the same disc image on the faithful app's first launch to grant it access. Android does not transfer the old app's document permissions to a separate app. If the only copy of the disc is inside the old app, copy/export it to a shared folder or select it through the old app's document provider while that app remains installed. Settings may be copied too; gameplay enhancements remain disabled by this build.

To build the untrimmed upstream UI explicitly, use `-DXD_FAITHFUL_ONLY=OFF` with upstream packaging; the included `android/` package is for this faithful edition.
