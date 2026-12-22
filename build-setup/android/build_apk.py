#!/usr/bin/env python3
"""Packs an Android build of Khymera Engine into an installable APK (docs/ANDROID.md).

    cmake --workflow --preset android-arm64
    python3 build-setup/android/build_apk.py --build build-android-arm64 --out dist/android/khy-demos.apk

Every game the build made (lib<game>.so from khy_add_game) goes in, with a
list to pick one from; --game picks one or more instead, and an APK with a
single game starts it directly (the benchmark APK). The build's bin/ folder
(shaders, fonts, moods, UI, scripts) goes into the APK's assets and is
unpacked on the first start (khy::platform::bundledFilesDir).

Needs the Android SDK ($ANDROID_HOME: build-tools and a platform), the NDK
($ANDROID_NDK_HOME, for llvm-strip) and a JDK (javac, keytool). Nothing is
downloaded: the whole APK is made with the SDK's own command-line tools
(aapt2, d8, zipalign, apksigner), no Gradle.

Signing: --keystore (with KHY_ANDROID_KEYSTORE_PASSWORD in the environment)
signs with your key, so an update installs over the previous version. With
no keystore, a bundle (.aab) uses the upload key in its documented place
when it exists (build-setup/android/upload_key.py, docs/ANDROID.md "Store builds");
otherwise a local key is made once in the build folder: fine for testing, but a phone only accepts
an update signed by the same key. A password is never printed or put on a
command line; the tools read it from the environment.

Store builds: --store makes an Android App Bundle (.aab) for Google Play
from one game of a shipping build (the android-arm64-store preset), with
the target API level Play asks for and the upload key; it never uploads
anything. --aab alone makes a bundle without the store checks. Bundles
need bundletool (--bundletool or $KHY_BUNDLETOOL).
"""
import argparse
import json
import os
import re
import secrets
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "packaging"))
import runtime_layout  # noqa: E402  saves and settings stay out of an app
sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_apk_commit  # noqa: E402  a library of another commit is never packaged

REPO = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
MIN_SDK = 28  # Android 9: the engine's Vulkan and API floor (CMakePresets.json)
TARGET_SDK = 35  # sideloaded APKs (docs/ANDROID.md)
# Google Play: new apps and updates must target API 36 (Android 16) since
# 31 August 2026 (developer.android.com/google/play/requirements/target-sdk).
# Raise this when Play raises its floor (every August).
PLAY_TARGET_SDK = 36
PLAY_BASE_MODULE_LIMIT = 200 * 1024 * 1024  # Play's download limit for the base module, compressed
BUNDLETOOL_VERSION = "1.18.3"  # the version docs/ANDROID.md and the Android Docker image use
DEFAULT_KEY_ALIAS = "khy"  # docs/ANDROID.md and upload_key.py make their keys under this name
ABIS = ("arm64-v8a", "x86_64")  # phones; the emulator on a PC (docs/VM_TESTS.md)


def die(msg):
    print(f"build_apk.py: error: {msg}", file=sys.stderr)
    sys.exit(1)


def run(cmd, **kw):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kw)
    # Tools that succeed quietly are expected; any output from a successful
    # run is shown, so a warning is never hidden (the zero-warnings rule).
    out = (r.stdout + r.stderr).strip()
    if r.returncode != 0:
        die(f"{Path(str(cmd[0])).name} failed:\n{out}")
    if out:
        print(out)
    return r


def newest(folder, what):
    items = sorted((p for p in folder.iterdir() if p.is_dir()), key=lambda p: [int(x) if x.isdigit() else -1 for x in re.split(r"[.-]", p.name)])
    if not items:
        die(f"no {what} in {folder}")
    return items[-1]


def git(*args):
    try:
        return subprocess.run(["git", "-C", str(REPO), *args], capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


def game_title(bin_dir, lib):
    manifest = bin_dir / "marketplace" / lib / "game.json"
    try:
        title = json.loads(manifest.read_text(encoding="utf-8")).get("title", "")
        if title:
            return title
    except (OSError, ValueError):
        pass
    return lib.replace("_", " ").title()


def all_opted_in_debug_tools(games):
    """True when every game of the app (the benchmark collector aside) says "debugTools": true in its game.json, the same
    lookup as a desktop export (tools/packaging/export_game.py). A private app (--cooked) counts as an export, so without the
    runtime's debug-tools marker it draws no developer panel: the showcase's own panel is one (G833, phone 1b4d7f313:
    "developer panels HIDDEN"). The marker is one for the whole app, so it is written only when all its games asked."""
    import export_game  # noqa: E402  tools/packaging is on sys.path (above); imported here, only a private app needs it

    real = [g for g in games if g != BENCHMARK_COLLECTOR]
    return bool(real) and all(export_game.opted_in_debug_tools(g) for g in real)


def is_proof_build(version_name, store):
    """A proof (test) app: its --version-name starts with "proof" (BUILD's proof-<commit> names) and it is not for a store. A private
    (--cooked) one then carries the runtime marker proof-build, so a run started with KHY_DEV_CONSOLE=1 gets the developer console
    and with it KHY_SCENARIO (khy/RuntimeFolder.h devConsoleAllowed). A store or public app never carries it."""
    return version_name.lower().startswith("proof") and not store


def is_impostor_card(rel):
    """games/<game>/impostors/<name>.impostor.json, .impostor.png, .impostor_normal.png (khy_impostor, ./khy bake)."""
    parts = rel.lower().split("/")
    return (len(parts) == 4 and parts[0] in ("games", "demos", "marketplace") and parts[2] == "impostors"
            and parts[3].endswith((".impostor.json", ".impostor.png", ".impostor_normal.png")))


def looks_like_paid_art(rel, private=False):
    # Same rule as tools/packaging/package.sh: paid packs (Synty) are
    # never shipped, whatever a local build folder holds.
    # private: a private art build (--cooked) carries its games' impostor cards, pictures of the packs' models, as it
    # carries the models themselves; a public build never does (cards are made on each machine and never committed).
    low = rel.lower()
    if private and is_impostor_card(rel):
        return False
    if low in ("assets/animations/ual1_standard.fbx", "assets/animations/ual2_starter_rm.fbx"):
        return False  # Quaternius' CC0 animation libraries, in the repository (art_guard.sh lets the same two through)
    if low.startswith("assets/animals/quaternius/") and low.endswith(".fbx") and low.count("/") == 3:
        return False  # Quaternius' CC0 farm animals (farm_demo copies them into bin/; art_guard.sh lets them through too)
    if low.startswith("assets/bodies/ubc_female/") and low.endswith(".fbx") and low.count("/") == 3:
        return False  # the jiggle demo's woman, Quaternius' CC0 Universal Base Characters (art_guard.sh lets her through too)
    if low.startswith("assets/kits/") and low.endswith(".kit.json") and low.count("/") == 2:
        return False  # a kit tag file (names, roles, tags, sizes: never a mesh), as tools/packaging/art_guard.sh lets through
    in_manual = low.startswith("manual/") or "/manual/" in low
    if not in_manual and any(s in low for s in ("synty", "polygon", "/sourcefiles/")):
        return True  # (a manual page named after a pack is text; a model in the manual is still refused below, by its type)
    return low.endswith((".fbx", ".unitypackage", ".prefab", ".controller", ".mat"))


BENCHMARK_COLLECTOR = "khy_benchmark"


SUITE = REPO / "tools" / "benchmarks" / "suite.yaml"


def benchmark_suite():
    """The benchmark suite (tools/benchmarks/suite.yaml) as JSON with every
    default filled in, for BenchmarkActivity."""
    try:
        import yaml
    except ImportError:
        die("--benchmark needs PyYAML (apt install python3-yaml) to read the benchmark suite")
    path = SUITE
    suite = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    defaults = suite.get("defaults") or {}
    demos = []
    for d in suite.get("demos") or []:
        demos.append({
            "id": d["id"],
            "exe": d.get("exe", d["id"]),
            "title": d.get("title", d["id"]),
            "seconds": float(d.get("seconds", defaults.get("seconds", 20))),
            "warmup": float(d.get("warmup", defaults.get("warmup", 3))),
            "env": {str(k): str(v) for k, v in (d.get("env") or {}).items()},
            "synty": bool(d.get("synty", False)),
            "quick": bool(d.get("quick", True)),
        })
    if not demos:
        die(f"{path} lists no demos")
    return {"load_timeout": float(defaults.get("load_timeout", 120)), "demos": demos}


def is_elf(path):
    with open(path, "rb") as f:
        return f.read(4) == b"\x7fELF"


# Libraries every Android device has (the NDK's stable system libraries):
# a game may need these without shipping them.
SYSTEM_LIBS = {"libc.so", "libm.so", "libdl.so", "liblog.so", "libandroid.so", "libz.so", "libEGL.so", "libGLESv1_CM.so",
               "libGLESv2.so", "libGLESv3.so", "libvulkan.so", "libOpenSLES.so", "libaaudio.so", "libjnigraphics.so",
               "libmediandk.so", "libnativewindow.so", "libsync.so", "libcamera2ndk.so", "libbinder_ndk.so"}


def native_libraries(roots, build, readelf):
    """The game libraries plus every shared library of the build they need
    (RmlUi, spdlog, ...), found by following DT_NEEDED."""
    built = {}
    for p in build.rglob("*.so"):
        if "android-libs" not in p.parts and "apk" not in p.parts:
            built.setdefault(p.name, p)
    result, todo = {}, list(roots)
    while todo:
        lib = todo.pop()
        if lib.name in result:
            continue
        result[lib.name] = lib
        dyn = subprocess.run([str(readelf), "-d", str(lib)], capture_output=True, text=True, check=True).stdout
        for needed in re.findall(r"\(NEEDED\)\s+Shared library: \[([^\]]+)\]", dyn):
            if needed in SYSTEM_LIBS:
                continue
            if needed not in built:
                die(f"{lib.name} needs {needed}, which is neither in the build nor on every Android device")
            todo.append(built[needed])
    return sorted(result.values(), key=lambda p: p.name)


def config_home():
    return Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")


def default_upload_key():
    """Where build-setup/android/upload_key.py makes the upload key (docs/ANDROID.md
    "Store builds"): outside the repository, never committed."""
    return config_home() / "khymera-engine" / "android" / "upload.keystore"


def read_password_file(path):
    """The keystore's password from the file next to it. Refused when other
    users could read it. Its content is never printed."""
    if os.name == "posix" and path.stat().st_mode & 0o077:
        die(f"{path} can be read by other users: chmod 600 it")
    password = path.read_text(encoding="utf-8").strip()
    if not password:
        die(f"{path} is empty")
    return password


def signing_key(args, build, store):
    """(keystore, password, is_test_key). In order: --keystore, then
    $KHY_ANDROID_KEYSTORE, then the upload key's documented place; the
    password from $KHY_ANDROID_KEYSTORE_PASSWORD, else <keystore>.password."""
    named = args.keystore or os.environ.get("KHY_ANDROID_KEYSTORE", "")
    # Sideloaded APKs keep the local test key unless a key is named, so an
    # APK already on a phone still updates; bundles look for the upload key.
    keystore = Path(named).expanduser() if named else default_upload_key() if args.aab else None
    if named and not keystore.is_file():
        die(f"keystore {keystore} does not exist")
    if keystore and keystore.is_file():
        password = os.environ.get("KHY_ANDROID_KEYSTORE_PASSWORD", "")
        password_file = Path(str(keystore) + ".password")
        if not password and password_file.is_file():
            password = read_password_file(password_file)
        if not password:
            die(f"no password for {keystore}: set $KHY_ANDROID_KEYSTORE_PASSWORD or put it in {password_file} (chmod 600)")
        return keystore, password, False
    if store:
        die(f"a store build is signed with the upload key, and there is none at {default_upload_key()}: "
            "make it once with python3 build-setup/android/upload_key.py (docs/ANDROID.md \"Store builds\")")
    # The local test key: made once per machine, its password a random one in <keystore>.password (chmod 600), never in
    # the source (G235: the old fixed password was written here; it goes in the history purge, docs/RELEASE_CHECKLIST.md).
    # $KHY_ANDROID_TEST_KEYSTORE puts it elsewhere (a private folder the build can see).
    named_test = os.environ.get("KHY_ANDROID_TEST_KEYSTORE", "")
    keystore = Path(named_test).expanduser() if named_test else build / "apk" / "local-test.keystore"
    password_file = Path(str(keystore) + ".password")
    if keystore.exists():
        password = os.environ.get("KHY_ANDROID_TEST_KEYSTORE_PASSWORD", "")
        if not password and password_file.is_file():
            password = read_password_file(password_file)
        if not password:
            die(f"no password for the test key {keystore}: write it into {password_file} (one line, chmod 600) or set "
                "$KHY_ANDROID_TEST_KEYSTORE_PASSWORD. A key made before 2026-12-05 has the password the source used to hold "
                "(Kees's key backup has it); a new key makes its own")
        return keystore, password, True
    keystore.parent.mkdir(parents=True, exist_ok=True)
    password = secrets.token_urlsafe(24)
    fd = os.open(password_file, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        f.write(password + "\n")
    run(["keytool", "-genkeypair", "-keystore", keystore, "-storepass:env", "KHY_KS_PASS", "-keypass:env", "KHY_KS_PASS",
         "-alias", args.key_alias or DEFAULT_KEY_ALIAS, "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=Khymera Engine local test"],
        env=dict(os.environ, KHY_KS_PASS=password))  # (not on the command line: other users see a process's arguments)
    return keystore, password, True


def key_alias(keystore, password, named=""):
    """The name of the key in the keystore to sign with: the one asked for (--key-alias), else "khy" as docs/ANDROID.md
    makes it, else the keystore's only key whatever its name. CI signs with a key made by hand, and apksigner's own
    message for another name (entry "khy" does not contain a key) sends you looking for a broken file. The names in the
    keystore are never printed: a CI log is public."""
    r = subprocess.run(["keytool", "-J-Duser.language=en", "-list", "-keystore", str(keystore), "-storepass:env", "KHY_KS_PASS"],
                       capture_output=True, text=True, env=dict(os.environ, KHY_KS_PASS=password))
    if r.returncode != 0:
        die(f"keytool could not open the keystore {keystore}: is it the whole file, and is the password this keystore's?")
    # "khy, Dec 22, 2026, PrivateKeyEntry, " (a certificate alone is a trustedCertEntry and signs nothing)
    keys = [m.group(1) for m in re.finditer(r"^(.+?), [^\n]*\bPrivateKeyEntry\b", r.stdout, re.M)]
    wanted = named or DEFAULT_KEY_ALIAS
    if wanted.lower() in (k.lower() for k in keys):  # (names in a keystore are not case-sensitive)
        return wanted
    if not keys:
        die(f"the keystore {keystore} holds no private key, so nothing can be signed with it: it needs the keystore keytool "
            "-genkeypair made, not an exported certificate")
    if named:
        die(f'the keystore {keystore} holds no key named "{named}" ({len(keys)} under other names)')
    if len(keys) > 1:
        die(f'the keystore {keystore} holds {len(keys)} keys and none is named "{wanted}": say which with --key-alias')
    print(f'note: the keystore\'s only key is not named "{wanted}"; signing with it')
    return keys[0]


def cmake_cache(build, name):
    try:
        for line in (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(name + ":"):
                return line.split("=", 1)[1].strip()
    except OSError:
        pass
    return ""


def find_bundletool(args):
    named = args.bundletool or os.environ.get("KHY_BUNDLETOOL", "")
    candidates = [Path(named).expanduser()] if named else [
        Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "khymera-engine" / f"bundletool-all-{BUNDLETOOL_VERSION}.jar",
        Path("/opt/bundletool") / f"bundletool-all-{BUNDLETOOL_VERSION}.jar",
    ]
    for c in candidates:
        if c.is_file():
            return c
    die(f"an .aab needs bundletool {BUNDLETOOL_VERSION} (Apache-2.0, github.com/google/bundletool/releases): "
        f"put bundletool-all-{BUNDLETOOL_VERSION}.jar at {candidates[0]} or pass --bundletool")


def aapt2_drops(rel):
    """Whether aapt2 leaves an asset out by its name (its default ignore list): a dot-name (.khy/project.json, row 87
    round 3) or a folder starting with "_" anywhere in the path."""
    parts = rel.split("/")
    return any(p.startswith(".") for p in parts) or any(p.startswith("_") for p in parts[:-1])


def set_aside_named(assets, aside):
    """Moves assets aapt2 would get wrong out of its folder, as (file, name in the zip): a non-ASCII name (aapt2 writes it
    as other characters than khy_bundle.txt has, so the phone finds no such asset; zipfile keeps the UTF-8 name), and a
    name aapt2 leaves out (aapt2_drops)."""
    moved = []
    for f in sorted(p for p in assets.rglob("*") if p.is_file()):
        rel = f.relative_to(assets).as_posix()
        if not rel.isascii() or aapt2_drops(rel):
            to = aside / rel
            to.parent.mkdir(parents=True, exist_ok=True)
            f.rename(to)
            moved.append((to, "assets/" + rel))
    return moved


def write_bundle(work, proto_apk, libs, abi, strip, bundletool, out_unsigned, named=()):
    """An App Bundle's base module from aapt2's proto-format APK: the
    manifest under manifest/, the code under dex/, the rest as it is;
    bundletool then turns the module into the .aab."""
    base = work / "base.zip"
    with zipfile.ZipFile(proto_apk) as src, zipfile.ZipFile(base, "w", compression=zipfile.ZIP_DEFLATED) as dst:
        for item in src.infolist():
            name = item.filename
            if name == "AndroidManifest.xml":
                name = "manifest/AndroidManifest.xml"
            dst.writestr(name, src.read(item))
        for file, name in named:
            dst.write(file, name)
        dst.write(work / "dex" / "classes.dex", "dex/classes.dex")
        for lib in libs:
            stripped = work / "lib" / lib.name
            run([strip, "--strip-unneeded", "-o", stripped, lib])
            dst.write(stripped, f"lib/{abi}/{lib.name}")
    # Native libraries stay uncompressed in the APKs Play makes, so they are
    # loaded straight from the APK, 16 KB aligned.
    config = work / "BundleConfig.json"
    config.write_text(json.dumps({"optimizations": {"uncompressNativeLibraries": {"enabled": True},
                                                    "uncompressDexFiles": {"enabled": True}}}), encoding="utf-8")
    out_unsigned.unlink(missing_ok=True)
    run(["java", "-jar", bundletool, "build-bundle", f"--modules={base}", f"--config={config}", f"--output={out_unsigned}"])
    return base


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", required=True, help="the Android CMake build folder (build-android-arm64)")
    ap.add_argument("--out", required=True, help="the .apk to write")
    ap.add_argument("--game", action="append", default=[], help="a game to include (its CMake target); repeat for more; default: all")
    ap.add_argument("--benchmark", action="store_true",
                    help="the benchmark app: every game, started by the benchmark screen that runs the suite and shares the results")
    ap.add_argument("--label", default="", help="the app's name on the phone (default: the game's title, or 'Khymera Demos')")
    ap.add_argument("--package", default="", help="Android package id (default: com.kreativekompas.khy.<game> or .demos)")
    ap.add_argument("--version-name", default="", help="default: git describe")
    ap.add_argument("--version-code", type=int, default=0, help="default: the number of commits")
    ap.add_argument("--keystore", default="",
                    help="keystore to sign with (default: $KHY_ANDROID_KEYSTORE, else the upload key from build-setup/android/upload_key.py if there is one); "
                         "password in $KHY_ANDROID_KEYSTORE_PASSWORD or <keystore>.password")
    ap.add_argument("--no-manual", action="store_true", help="leave the engine's manual (runtime/manual/) out of the app")
    ap.add_argument("--aab", action="store_true", help="write an Android App Bundle (.aab) instead of an APK (needs bundletool)")
    ap.add_argument("--store", action="store_true",
                    help="a Google Play bundle: implies --aab; one game, a shipping build (android-arm64-store preset), "
                         f"target API {PLAY_TARGET_SDK}, signed with the upload key. Nothing is uploaded.")
    ap.add_argument("--target-sdk", type=int, default=0, help=f"target API level (default {TARGET_SDK}, or {PLAY_TARGET_SDK} with --store)")
    ap.add_argument("--bundletool", default="", help=f"bundletool-all-{BUNDLETOOL_VERSION}.jar (default: $KHY_BUNDLETOOL or ~/.cache/khymera-engine/)")
    ap.add_argument("--key-alias", default="",
                    help=f'the key\'s name in the keystore (default: "{DEFAULT_KEY_ALIAS}", else the keystore\'s only key)')
    ap.add_argument("--cooked", default="",
                    help="art cooked with khy_cook for this build's key (tools/bake --assets DIR --only android): "
                         "added under assets/; for PRIVATE builds only, never a public release")
    args = ap.parse_args()
    if args.store:
        args.aab = True
    target_sdk = args.target_sdk or (PLAY_TARGET_SDK if args.store else TARGET_SDK)
    if args.store and target_sdk < PLAY_TARGET_SDK:
        die(f"Google Play needs target API {PLAY_TARGET_SDK} or newer")
    if args.aab != args.out.endswith(".aab"):
        die("--aab/--store write a .aab, an APK a .apk: check --out")

    build = Path(args.build).resolve()
    bin_dir = build / "bin"
    if not (bin_dir / "shaders").is_dir():
        die(f"{bin_dir} has no shaders/ folder: build the android-arm64 preset first")
    # The ABI is the one the build folder was made for (android-arm64 or
    # android-x86_64 preset); an APK holds one.
    found = [a for a in ABIS if (build / "android-libs" / a).is_dir()]
    if len(found) != 1:
        die(f"{build / 'android-libs'} should hold exactly one of {', '.join(ABIS)}; found {', '.join(found) or 'none'}: "
            "build the android-arm64 (or android-x86_64) preset first")
    abi = found[0]
    lib_dir = build / "android-libs" / abi

    sdk = Path(os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT") or "")
    ndk = Path(os.environ.get("ANDROID_NDK_HOME") or "")
    if not sdk.is_dir():
        die("set ANDROID_HOME to the Android SDK")
    if not ndk.is_dir():
        die("set ANDROID_NDK_HOME to the Android NDK")
    tools = newest(sdk / "build-tools", "build-tools")
    platform_dir = sdk / "platforms" / f"android-{target_sdk}"
    android_jar = platform_dir / "android.jar"
    if not android_jar.is_file():
        die(f"{android_jar} is missing: sdkmanager 'platforms;android-{target_sdk}'")
    bundletool = find_bundletool(args) if args.aab else None
    llvm_bin = next(iter((ndk / "toolchains" / "llvm" / "prebuilt").glob("*/bin")), None)
    if not llvm_bin:
        die(f"no LLVM tools in {ndk}")
    strip, readelf = llvm_bin / "llvm-strip", llvm_bin / "llvm-readelf"
    sdl_java = build / "_deps" / "sdl3-src" / "android-project" / "app" / "src" / "main" / "java"
    if not sdl_java.is_dir():
        die(f"{sdl_java} is missing: SDL's Java sources come with the SDL source the build fetched")

    available = sorted(p.name[3:-3] for p in lib_dir.glob("lib*.so"))
    # khy_benchmark is not a game: in the benchmark app it only turns the
    # demos' reports into the results file (BenchmarkActivity).
    games = args.game or [g for g in available if g != BENCHMARK_COLLECTOR]
    if args.benchmark and BENCHMARK_COLLECTOR in available and BENCHMARK_COLLECTOR not in games:
        games.append(BENCHMARK_COLLECTOR)
    for g in games:
        if g not in available:
            die(f"no lib{g}.so in {lib_dir} (built: {', '.join(available)})")
    if not games:
        die(f"no games in {lib_dir}")
    single = len(games) == 1 and not args.benchmark
    other_games = set(available) - set(games)
    if args.store:
        # A store app is one game that starts straight away, without the
        # developer tools (KHY_SHIPPING, docs/ANTI_CHEAT.md) or paid art.
        if not single:
            die("a store build holds one game: pass exactly one --game, and no --benchmark")
        if cmake_cache(build, "KHY_SHIPPING").upper() not in ("ON", "TRUE", "1", "YES"):
            die(f"{build} is not a shipping build: use the android-arm64-store preset (KHY_SHIPPING=ON)")
        if args.cooked:
            die("--cooked art is for private builds only, never a store")

    if args.benchmark:
        label, suffix = "Khymera Benchmark", "benchmark"
    elif single:
        label, suffix = game_title(bin_dir, games[0]), re.sub(r"[^a-z0-9_]", "_", games[0].lower())
    else:
        label, suffix = "Khymera Demos", "demos"
    label = args.label or label
    package = args.package or f"com.kreativekompas.khy.{suffix}"
    version_name = args.version_name or git("describe", "--tags", "--always") or "dev"
    version_code = args.version_code or int(git("rev-list", "--count", "HEAD") or "1")

    work = build / "apk" / package
    shutil.rmtree(work, ignore_errors=True)
    for sub in ("classes", "dex", "res", "assets", "lib"):
        (work / sub).mkdir(parents=True)

    # --- Manifest -------------------------------------------------------
    launcher_intent = '<intent-filter><action android:name="android.intent.action.MAIN" /><category android:name="android.intent.category.LAUNCHER" /></intent-filter>'
    start = "benchmark" if args.benchmark else "game" if single else "launcher"
    values = {
        "PACKAGE": package,
        "VERSION_CODE": str(version_code),
        "VERSION_NAME": version_name,
        "LABEL": label.replace("&", "&amp;").replace('"', "&quot;").replace("<", "&lt;"),
        "DEFAULT_GAME": games[0],
        # An APK's libraries are deflated, so they are unpacked at install;
        # in a bundle bundletool stores them uncompressed and aligned.
        "EXTRACT_NATIVE_LIBS": "false" if args.aab else "true",
    }
    for activity in ("launcher", "game", "benchmark"):
        values[f"{activity.upper()}_EXPORTED"] = "true" if activity == start else "false"
        values[f"{activity.upper()}_INTENT"] = launcher_intent if activity == start else ""
    manifest = (HERE / "AndroidManifest.xml").read_text(encoding="utf-8")
    manifest = re.sub(r"@([A-Z_]+)@", lambda m: values[m.group(1)], manifest)
    (work / "AndroidManifest.xml").write_text(manifest, encoding="utf-8")

    # --- Java: SDL's activity + ours -> classes.dex ----------------------
    # SDL's Java prints one note that it uses deprecated APIs: its calls for
    # older Android versions (Vibrator.vibrate(long), ...), each behind an
    # SDK_INT check, since the newer APIs don't exist on Android 9. Ours
    # is held to every lint check, with warnings as errors.
    sdl_sources = sorted(str(p) for p in sdl_java.rglob("*.java"))
    run(["javac", "--release", "11", "-classpath", android_jar, "-d", work / "classes", *sdl_sources])
    our_sources = sorted(str(p) for p in (HERE / "java").rglob("*.java"))
    run(["javac", "--release", "11", "-Xlint:all", "-Werror", "-classpath", f"{android_jar}{os.pathsep}{work / 'classes'}", "-d", work / "classes", *our_sources])
    classes = sorted(str(p) for p in (work / "classes").rglob("*.class"))
    run([tools / "d8", "--release", "--min-api", str(MIN_SDK), "--lib", android_jar, "--output", work / "dex", *classes])

    # --- Resources: the launcher icon ------------------------------------
    # Every density plus the adaptive icon (tools/branding/make_icons.py, docs/BRANDING.md).
    shutil.copytree(REPO / "assets" / "branding" / "generated" / "android", work / "res-src")
    run([tools / "aapt2", "compile", "--dir", work / "res-src", "-o", work / "res" / "res.zip"])

    # --- Assets: the build's bin/ folder, and the lists the app reads ----
    assets = work / "assets"
    bundle = []
    for path in sorted(bin_dir.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(bin_dir).as_posix()
        parts = rel.split("/")
        if len(parts) > 2 and parts[0] in ("games", "marketplace") and parts[1] in other_games:
            continue  # another game's own files: an app carries its own games' and the engine's shared ones
        if rel.startswith("benchmark/"):
            continue  # the desktop benchmark's folder (a stale one in an old build tree); the suite is added below
        if rel.endswith((".log", ".part")) or path.name == "imgui.ini" or runtime_layout.personal(rel) or is_elf(path):
            continue  # run logs, saves and settings, and the host-side tools the build also made
        if args.no_manual and rel.startswith(("runtime/manual/", "manual/")):
            continue
        if looks_like_paid_art(rel, private=bool(args.cooked)):
            die(f"refusing to package paid/third-party art found in {bin_dir}: {rel}")
        dest = assets / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, dest)
        bundle.append((path.stat().st_size, rel))
    if args.cooked:
        # Cooked art (docs/COOKED_ART.md), like package.sh --cooked: under
        # assets/, and every file must be cooked (KHYCOOK2), never raw art.
        cooked = Path(args.cooked).resolve()
        if not cooked.is_dir():
            die(f"--cooked folder '{cooked}' does not exist")
        for path in sorted(cooked.rglob("*")):
            if not path.is_file():
                continue
            if path.suffix.lower() in (".txt", ".json", ".yaml", ".yml"):
                pass  # the sound mapping and SOUND_CREDITS.txt: names and licence lines, never art
            else:
                with open(path, "rb") as f:
                    if f.read(8) != b"KHYCOOK2":
                        die(f"--cooked holds a file that isn't cooked art: {path}")
            rel = "assets/" + path.relative_to(cooked).as_posix()
            dest = assets / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, dest)
            bundle.append((path.stat().st_size, rel))
    licences = subprocess.run([str(REPO / "tools/packaging/third_party_licenses.sh"), "--platform", "android", "--deps", str(build / "_deps")],
                              capture_output=True, text=True)
    if licences.returncode != 0:
        die("third_party_licenses.sh failed:\n" + licences.stderr)
    texts = [("THIRD_PARTY_LICENSES.txt", licences.stdout), ("LICENSE.txt", (REPO / "LICENSE").read_text(encoding="utf-8"))]
    if args.cooked:
        # A private export reads only its own files and has no editor (docs/ISOLATION.md): the same marker as a desktop export's runtime/isolated.
        texts.append(("isolated", "This game reads only the files it carries: nothing from the PC it was made on.\n"))
        if all_opted_in_debug_tools(games):  # game.json "debugTools": true, as runtime/debug-tools in a desktop export
            texts.append(("debug-tools", "This game kept its developer panels (game.json \"debugTools\": true).\n"))
        if is_proof_build(version_name, args.store):  # KHY_DEV_CONSOLE=1 may turn the console on (scenarios in phone proof runs)
            texts.append(("proof-build", "A proof build: KHY_DEV_CONSOLE=1 turns the developer console on (KHY_SCENARIO). Never in a store build.\n"))
    if args.benchmark:
        # Unpacked with the rest, for khy_benchmark --collect --suite.
        texts.append(("benchmark/benchmark_suite.yaml", SUITE.read_text(encoding="utf-8")))
    for name, text in texts:
        (assets / name).parent.mkdir(parents=True, exist_ok=True)
        (assets / name).write_text(text, encoding="utf-8")
        bundle.append((len(text.encode("utf-8")), name))
    build_id = f"{version_name} {version_code} {git('rev-parse', 'HEAD') or 'unknown'}"
    (assets / "khy_bundle.txt").write_text(f"bundle {build_id}\n" + "".join(f"{size} {rel}\n" for size, rel in bundle), encoding="utf-8")
    if args.benchmark:
        (assets / "khy_suite.json").write_text(json.dumps(benchmark_suite(), indent=1), encoding="utf-8")
    (assets / "khy_games.txt").write_text("".join(f"{g}\t{game_title(bin_dir, g)}\n" for g in games), encoding="utf-8")

    # --- Link, then add the code and the native libraries ----------------
    # Never package a library of another commit than the APK says (13 Dec 2026: the build step was skipped and hours-old
    # libraries went out under the new commit's name).
    head = git("rev-parse", "HEAD")
    named = check_apk_commit.commit_in_label(version_name)
    if head and named and not head.startswith(named):
        die(f"--version-name names commit {named}, the source is at {head[:10]}")
    for g in games:
        lib = lib_dir / f"lib{g}.so"
        wrong = check_apk_commit.check_library(lib.name, lib.read_bytes(), named or head) if named or head else ""
        if wrong:
            die(wrong)
    libs = native_libraries([lib_dir / f"lib{g}.so" for g in games], build, readelf)
    keystore, password, test_key = signing_key(args, build, args.store)
    alias = key_alias(keystore, password, args.key_alias)
    out = Path(args.out).resolve()
    out.parent.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, KHY_KS_PASS=password)
    named = set_aside_named(assets, work / "named")
    if args.aab:
        proto = work / "proto.apk"
        run([tools / "aapt2", "link", "--proto-format", "-o", proto, "-I", android_jar, "--manifest", work / "AndroidManifest.xml",
             "--min-sdk-version", str(MIN_SDK), "--target-sdk-version", str(target_sdk), "-A", assets, work / "res" / "res.zip"])
        unsigned_aab = work / "unsigned.aab"
        base = write_bundle(work, proto, libs, abi, strip, bundletool, unsigned_aab, named)
        if args.store and base.stat().st_size > PLAY_BASE_MODULE_LIMIT:
            die(f"the base module is {base.stat().st_size / 2**20:.0f} MB; Play takes at most {PLAY_BASE_MODULE_LIMIT // 2**20} MB "
                "(bigger games need asset packs, not set up yet)")
        # An .aab is signed like a .jar (apksigner is for APKs only).
        run(["jarsigner", "-keystore", keystore, "-storepass:env", "KHY_KS_PASS", "-keypass:env", "KHY_KS_PASS",
             "-sigalg", "SHA256withRSA", "-digestalg", "SHA-256", "-signedjar", out, unsigned_aab, alias], env=env)
        verify = subprocess.run(["jarsigner", "-verify", str(out)], capture_output=True, text=True)
        if verify.returncode != 0 or "jar verified" not in verify.stdout:
            die(f"jarsigner could not verify {out}:\n{verify.stdout}{verify.stderr}")
        if test_key:
            print(f"note: signed with the local test key {keystore}; Play takes only bundles signed with the upload key")
        size = out.stat().st_size / (1024 * 1024)
        print(f"built {out} ({size:.1f} MB): {label} [{package} {version_name} ({version_code})], target API {target_sdk}, {abi}, "
              f"{len(games)} game(s): {', '.join(games)}" + (" -- store bundle, not uploaded" if args.store else ""))
        return

    unsigned = work / "unsigned.apk"
    run([tools / "aapt2", "link", "-o", unsigned, "-I", android_jar, "--manifest", work / "AndroidManifest.xml",
         "--min-sdk-version", str(MIN_SDK), "--target-sdk-version", str(target_sdk), "-A", assets, work / "res" / "res.zip"])
    with zipfile.ZipFile(unsigned, "a", compression=zipfile.ZIP_DEFLATED) as apk:
        apk.write(work / "dex" / "classes.dex", "classes.dex")
        for file, name in named:
            apk.write(file, name)
        for lib in libs:
            stripped = work / "lib" / lib.name
            run([strip, "--strip-unneeded", "-o", stripped, lib])
            apk.write(stripped, f"lib/{abi}/{lib.name}")
    with zipfile.ZipFile(unsigned) as apk:
        have = set(apk.namelist())
    missing = [rel for _, rel in bundle if "assets/" + rel not in have]
    if missing:
        die(f"{len(missing)} file(s) of khy_bundle.txt are not in the APK under that name, e.g. {missing[0]}")
    aligned = work / "aligned.apk"
    run([tools / "zipalign", "-P", "16", "-f", "4", unsigned, aligned])

    # --- Sign -----------------------------------------------------------
    if test_key:
        print(f"note: signed with the local test key {keystore}; a phone only installs an update signed with the same key")
    run([tools / "apksigner", "sign", "--ks", keystore, "--ks-key-alias", alias, "--ks-pass", "env:KHY_KS_PASS",
         "--key-pass", "env:KHY_KS_PASS", "--out", out, aligned], env=env)
    run([tools / "apksigner", "verify", out])
    size = out.stat().st_size / (1024 * 1024)
    print(f"built {out} ({size:.1f} MB): {label} [{package} {version_name} ({version_code})], {abi}, {len(games)} game(s): {', '.join(games)}")


if __name__ == "__main__":
    main()
