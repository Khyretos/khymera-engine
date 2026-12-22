# Android

Khymera games run on Android phones and tablets with Vulkan: Android 9 or
newer, a 64-bit (arm64) CPU, and a GPU driver with Vulkan 1.0 or newer.
That covers nearly every phone sold since 2019.

The APK is **sideloaded**: you send people a link, they download it and
install it. A game can also be built as a Google Play bundle (.aab),
ready to upload ("Store builds" below); uploading needs a paid Play
developer account and isn't done by any script here.

## Getting the APK

- **From a release** (for friends): the Releases page has
  `khymera-engine-<version>-android-arm64.apk` (the demos) and
  `khymera-engine-benchmark-<version>-android-arm64.apk` (the benchmark).
- **From the latest build** (needs a GitHub login): on the repository's
  **Actions** tab, open **CI**, click the newest run with a green tick,
  and under **Artifacts** at the bottom download **khy-android-arm64**. It
  is a zip holding `khy-demos.apk` and `khy-benchmark.apk`: unzip it (the
  phone's Files app can, or unzip on a PC and copy the APK to the phone
  over USB or a cloud drive).

## Installing an APK on a phone

1. Download the `.apk` on the phone (from a GitHub Release or a link
   someone sent you).
2. Open it. Android asks to allow installing apps from this source (your
   browser or file manager): allow it, then tap **Install**.
3. The app appears with the Khymera icon. The first start takes a
   few seconds longer: it unpacks the game's files.

If an update won't install ("App not installed as package conflicts"),
the new APK was signed with a different key: uninstall the old one first.

## What's in the APKs

| APK | What it holds |
|---|---|
| `khymera-engine-<version>-android-arm64.apk` (Releases) | Every demo, with a list to pick one from |
| `khymera-engine-benchmark-<version>-android-arm64.apk` (Releases) | **Khymera Benchmark**: plays every demo and sends back the results (below) |
| a single-game APK (`--game NAME`) | One game that starts straight away |

Each game in an APK is its own library (`lib<game>.so`) with the engine
inside. Picking a game starts it in its own process, so a game always
starts fresh; leaving it ends that process and returns to the list.

Paid art packs (Synty) are never put in a public APK (the packer refuses
raw art); demos built on them show their "assets not found" screen. For
your own phone and friends, `tools/bake --assets ~/Synty --only android`
makes private APKs with the art cooked in (below).

## The benchmark app

Khymera Benchmark runs the same suite as `khy_benchmark` on a PC
(docs/BENCHMARKS.md, `tools/benchmarks/suite.yaml`): **Run the benchmark**
(every demo) or **Quick run**. Every demo runs twice: all of them
sideways (landscape) first, then all of them upright (portrait); the
screen turns by itself. Each demo starts on its own, plays by
itself for its measured time and closes; a demo that crashes or hangs
(it gets its time plus the suite's `load_timeout`) is recorded as such
and the next one starts. At the end:

- the results are saved as one file in the app, and a copy goes to
  `Downloads/KHY Benchmark` (Android 10+);
- the phone's share menu opens, so the file can be sent by mail, chat or
  a cloud drive. Nothing is sent by itself. **Send the results** opens
  the menu again.

Step by step:

1. Install `khy-benchmark.apk` (above). It shows up as **Khymera Benchmark**.
2. Plug the phone in or charge it well, close other apps, and open
   Khymera Benchmark.
3. Tap **Run the benchmark**. The demos open one after another, each
   plays by itself for a short while; don't touch the screen. The whole
   run takes about twenty minutes (every demo sideways, then upright). (**Quick run** is shorter, for trying it out.)
4. When it's done the share menu opens: pick mail, a chat app or a cloud
   drive and send the file to whoever asked for it. Missed it? Tap
   **Send the results**, or find the file in `Downloads/KHY Benchmark`.

The file is the same results file `khy_benchmark` writes on a PC
(`khy-benchmark-<date>_<time>.json`, docs/BENCHMARKS.md): the app runs
the demos, then `khy_benchmark --collect` (inside the APK) puts their
reports and logs together. If that step fails, the run goes out as a zip
instead: `runs.json` (each demo's status and time), `reports/<id>.json`
and `logs/<id>.log`.

```
python3 build-setup/android/build_apk.py --build build-android-arm64 --benchmark --out dist/android/khy-benchmark.apk
```

## Screen orientation

A game follows the phone as it is turned, upright or sideways, and
respects the phone's rotation lock: people, and children most of all, turn
their phones all the time. On a turn the engine makes a new swapchain at
the new shape and every screen lays itself out again (menus are sized from
the screen's short side, so they keep their size). `KHY_ORIENTATION=landscape`
or `=portrait` holds a game one way; the benchmark app uses both to test
every demo both ways.

To see a phone's layout on a PC, open a game at a phone's shape and with
the phone settings: `KHY_WINDOW=720x1600 KHY_TARGET=android ./build/bin/games/duel`
(upright) or `KHY_WINDOW=1600x720` (sideways). Menus (RmlUi) are sized from
the screen's short side, and the F1 developer panels (ImGui) from the
screen's pixel density, so both read the same on a phone as on a PC.
Both keep to the screen's safe area: clear of the camera notch, the
rounded corners, the status bar and the navigation bar (which Android 15
draws the game under), plus a standard margin, so nothing is cut off at
an edge (docs/INPUT.md "Phone, PC and console").

## Controls

- **Touch**: a tap is a mouse click, so menus (RmlUi) work with a finger.
  The hints on screen are buttons: each action is a coloured button with
  its name on it, pressed with a finger (docs/INPUT.md "Touch screens").
  Every game also has on-screen controls (a stick, a look drag, buttons,
  pause) that players move, resize and rebind (docs/TOUCH.md).
- **Gamepads**: Bluetooth and USB controllers work as on a PC (SDL3), with
  the matching button prompts.
- **Back** (the system gesture or button) closes the game.
- A small tag on its side at the middle of the right edge names the game (and, in the
  benchmark, the orientation), so a screenshot says which demo it was.

## Building an APK yourself

With Docker (nothing else to install):

```
docker compose -f build-setup/docker-compose.yml run --rm android      # -> dist/android/khy-demos.apk
```

Or with the Android NDK r29 and SDK command-line tools installed
(`ANDROID_NDK_HOME` and `ANDROID_HOME` set; the SDK needs
`platforms;android-35` and `build-tools;35.0.0`, and a JDK 17+):

```
cmake --workflow --preset android-arm64
python3 build-setup/android/build_apk.py --build build-android-arm64 --out dist/android/khy-demos.apk
python3 build-setup/android/build_apk.py --build build-android-arm64 --game climb_race --out dist/android/climb-race.apk
```

`build_apk.py --help` lists the options (app name, package id, version,
signing key). No Gradle and no Android Studio: the APK is made with the
SDK's own tools (aapt2, d8, zipalign, apksigner).

Install it on a phone plugged in over USB (with USB debugging on) and
watch its log:

```
adb install -r dist/android/khy-demos.apk
adb logcat -s SDL khy
```

The engine's log (stdout and stderr) goes to logcat with the tag `khy`,
at each line's own level; with `KHY_LOG_FILE` set it is also written to
that file (the benchmark app does this per demo).

## With the Synty art (private builds)

The same bake that makes a private PC download with the demos' Synty art
(docs/COOKED_ART.md, docs/BAKING.md) makes phone APKs too, built in Docker:

```
tools/bake --assets ~/Synty --only android      # or no --only: every platform at once
# -> dist/khymera-engine-demos-friends-<date>-with-art-android-arm64.apk
#    dist/khymera-engine-benchmark-friends-<date>-with-art-android-arm64.apk
```

The art goes in cooked for that bake's key, like the PC download. Send
these to friends directly; never upload them to a public release.

## Signing

A phone only installs an update over an app signed with the same key.

- **Local builds** get a test key made once in the build folder
  (`build-android-arm64/apk/local-test.keystore`), with a random password in
  `local-test.keystore.password` beside it (chmod 600; never in the source).
  `KHY_ANDROID_TEST_KEYSTORE` puts the key somewhere private instead, and
  `KHY_ANDROID_TEST_KEYSTORE_PASSWORD` gives its password. A test key made
  before 5 Dec 2026 needs its `.password` file written once, by hand.
- **Store bundles** sign with the upload key ("Store builds" above).
- **CI and release builds** sign with the project key when the repository
  has the secrets `ANDROID_KEYSTORE_BASE64` (the keystore file, base64) and
  `ANDROID_KEYSTORE_PASSWORD`. Without them each build gets a new key, so
  every update needs an uninstall first.

The key's name in the keystore is `khy`; a keystore with one key under
another name works too, and `--key-alias` picks one of several.

Making the project key (keep the file and password safe: a lost key means
nobody can update the installed app):

```
keytool -genkeypair -keystore khy-release.keystore -alias khy -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=Kreative Kompas"
base64 -w0 khy-release.keystore   # -> the ANDROID_KEYSTORE_BASE64 secret
```

## Store builds

A store build is one game as an **Android App Bundle** (`.aab`), the file
Google Play takes. Nothing here uploads it: that is done by hand in the
Play Console, with a paid developer account.

What makes it store-ready:

- **A shipping build**: the `android-arm64-store` preset is
  `android-arm64` with `KHY_SHIPPING=ON`, so the developer tools (F1
  panels, the Lua console, hot reload, debug switches) are compiled out
  (docs/ANTI_CHEAT.md). `--store` refuses any other build.
- **One game** that starts straight away (no list of demos), never paid
  art (`--cooked` is refused).
- **Target API 36** (Android 16): Play's floor for new apps and updates
  since 31 August 2026. It goes up every August; `PLAY_TARGET_SDK` in
  `build-setup/android/build_apk.py` is the one place to raise it. The manifest says
  `appCategory="game"`, so big screens keep the game's orientation.
- **Native libraries uncompressed and 16 KB aligned** in the APKs Play
  makes from the bundle (64-bit only: arm64-v8a).
- **The base module under Play's 200 MB limit** (checked; bigger games
  would need asset packs, not set up yet).
- **Signed with the upload key** (below), never the local test key.

Once, make the upload key (it never leaves your machine; back it up):

```
python3 build-setup/android/upload_key.py          # makes it, prints its SHA-256 fingerprint
python3 build-setup/android/upload_key.py --check  # later: is it there and private?
```

It is kept in one place, outside the repository:

| File | What |
|---|---|
| `~/.config/khymera-engine/android/upload.keystore` | the upload key (PKCS12, alias `khy`), `chmod 600` |
| `~/.config/khymera-engine/android/upload.keystore.password` | its password, made at random, `chmod 600` |

(`$XDG_CONFIG_HOME` instead of `~/.config` when set.) The password is
never printed and never on a command line: the scripts give it to
keytool, jarsigner and bundletool through the environment or a private
file. `$KHY_ANDROID_KEYSTORE` and `$KHY_ANDROID_KEYSTORE_PASSWORD` (or
`--keystore`) point at another key, for CI. Play keeps the key that signs
what players install (Play App Signing); this is only the key that
proves an upload is yours, and a lost one can be reset through Play
support.

Then build the bundle and try it on a phone plugged in over USB, the way
Play would install it:

```
cmake --workflow --preset android-arm64-store
python3 build-setup/android/build_apk.py --build build-android-arm64-store --store --game tennis --out dist/android/tennis.aab
python3 build-setup/android/install_aab.py dist/android/tennis.aab
```

Bundles need **bundletool** 1.18.3 (Apache-2.0, a Java jar from
github.com/google/bundletool/releases): put `bundletool-all-1.18.3.jar`
in `~/.cache/khymera-engine/` or point `$KHY_BUNDLETOOL` at it (the Docker
image has it). The SDK needs `platforms;android-36` and
`build-tools;36.0.0`.

Before the first upload, decide the **package id** (default
`com.kreativekompas.khy.<game>`, `--package`): Play never lets an app
change it. The version code is the number of commits, so every later
build is higher, as Play requires.

## How it works

- **Games are libraries.** `khy_add_game()` (top-level `CMakeLists.txt`)
  makes a game an executable on desktops and a shared library on Android.
  Every game uses it instead of `add_executable`, so a new game builds for
  Android with no extra work.
- **SDL3 runs the app.** SDL's Java activity (from the SDL source the build
  fetches, not copied into this repository) creates the window and the
  Vulkan surface and calls the game's ordinary `main()`.
  `build-setup/android/java/.../GameActivity.java` tells it which library to load;
  `LauncherActivity.java` is the list of games; `BenchmarkActivity.java`
  runs the benchmark, passing each demo its settings as environment
  variables (GameActivity sets them before the library loads), and
  `ResultsProvider.java` lends the results file to the app it's shared
  with.
- **Game files are unpacked once.** The build's `bin/` folder (shaders,
  fonts, moods, UI, scripts) is stored in the APK's assets with a list of
  its files, `khy_bundle.txt`. The engine can't open files inside an APK
  by path, so on the first start after an install or update
  `khy::platform::bundledFilesDir()` copies them to the app's private
  storage, which becomes the working directory. Settings and saves are
  written there too and survive updates.
- **The screen turns.** Games run in landscape either way round. Phones
  report their screen in portrait; the swapchain is made upright and the
  system compositor rotates it (`SwapChain::compositorRotates()`).
- **Hardware target.** The `android` target (docs/PLATFORMS.md) starts
  games with no shadows, 70% render scale and a 60 fps cap; the player's
  own settings win.
- **16 KB pages.** Libraries are built with
  `ANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES` and aligned for the 16 KB memory
  pages of newer phones.

## FEMFX on phones

FEMFX (the soft and breakable bodies, the tennis ball) is written in x86
SSE/AVX2 instructions. On arm64 the same code is built on NEON through
SIMDe (third_party/simde/KHY_VENDORED.md), so the `android-arm64` preset
builds FEMFX, tennis and the physics demo.

What was checked, in an ARM64 emulator (qemu) on a PC, with
`khy_physics_lab` (fracture, free fall, resting stress, a ball shot at a
crate, falling rocks):

- nothing exploded or blew up, on any fracture pattern;
- resting stress (what decides whether a prop breaks under its own
  weight) is within 0.2% of the x86 build, and the strength at which the
  crate starts to break is the same;
- fracture piece counts differ by a piece or two. That is float
  rounding (NEON's square-root and reciprocal estimates are not bit-equal
  to x86's): the x86 build with SIMDe's plain C code instead of AVX2
  differs from native x86 by the same amount.

So a phone and a PC don't simulate FEMFX to the bit. Online tennis doesn't
need them to: the host sends its ball five times a second and a client
that drifts takes it (games/tennis/README.md). Speed is measured on a
real phone, not in the emulator.

## Not there yet

- Voice chat (it needs the microphone permission, asked at runtime).
- A 32-bit (armeabi-v7a) build. An x86_64 one exists for the Android
  emulator only (`android-x86_64` preset, docs/VM_TESTS.md), not for phones.
