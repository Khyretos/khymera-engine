#!/usr/bin/env python3
"""What ordinary tools get out of an export's archives (docs/RELEASE_CHECKLIST.md): each one is unpacked (tar, unzip,
unsquashfs, 7z) and every file is looked at by its first bytes. A picture, model or sound that opens is a hit; fonts and
the web manual are not counted, nor the AppImage's own desktop icon (the format needs it beside the program).

    python3 tools/packaging/extract_probe.py OUT     # OUT: one game's export folder (--out), with linux/, msi/ ...

Exit 1 when a package gives a hit or can't be unpacked, or OUT holds no package. Linux only (it asks the AppImage for
its offset)."""
import collections
import subprocess
import sys
import tempfile
from pathlib import Path


def kind(head):
    for magic, name in ((b"\x89PNG", "png"), (b"\xff\xd8\xff", "jpg"), (b"OggS", "ogg"), (b"fLaC", "flac"), (b"glTF", "glb/vrm"),
                        (b"Kaydara FBX", "fbx"), (b"#?RADIANCE", "hdr"), (b"#?RGBE", "hdr"), (b"8BPS", "psd"), (b"\xabKTX", "ktx2"),
                        (b"ID3", "mp3"), (b"BM", "bmp?")):
        if head.startswith(magic):
            return None if name == "bmp?" else name
    if head.startswith(b"RIFF") and head[8:12] in (b"WAVE", b"WEBP"):
        return head[8:12].decode().lower()
    return None


def look(root, icon=None):
    hits, packs, files = [], [], 0
    for p in root.rglob("*"):
        if not p.is_file() or p.is_symlink():
            continue
        files += 1
        rel = p.relative_to(root).as_posix()
        with open(p, "rb") as f:
            head = f.read(16)
        if head.startswith(b"KHYPACK1"):
            packs.append((rel, p.stat().st_size))
        elif (k := kind(head)) and "/manual/" not in rel and rel != icon:
            hits.append((k, rel))
    return files, hits, packs


def main(argv):
    if len(argv) != 2 or not Path(argv[1]).is_dir():
        print(__doc__, file=sys.stderr)
        return 2
    game_dir, made, bad = Path(argv[1]).resolve(), 0, 0
    for target, pattern in (("linux .tar.gz", "linux/*.tar.gz"), ("windows .zip", "windows/*.zip"), ("AppImage", "appimage/*.AppImage"),
                            ("installer .msi", "msi/*.msi")):
        found = sorted(game_dir.glob(pattern))
        if not found:
            print(f"{target}: not made")
            continue
        made += 1
        with tempfile.TemporaryDirectory(dir=game_dir) as t:
            t, a, icon = Path(t), str(found[0]), None
            if target.startswith("linux"):
                cmd = ["tar", "-xzf", a, "-C", str(t)]
            elif target.startswith("windows"):
                cmd = ["unzip", "-q", a, "-d", str(t)]
            elif target == "AppImage":
                off = subprocess.run([a, "--appimage-offset"], capture_output=True, text=True, check=True).stdout.strip()
                cmd = ["unsquashfs", "-q", "-n", "-o", off, "-d", str(t / "x"), a]
                icon = f"x/{found[0].name.rsplit('-', 2)[0]}.png"  # <game>-<version>-x86_64.AppImage
            else:
                cmd = ["7z", "x", "-y", f"-o{t}", a]
            r = subprocess.run(cmd, capture_output=True, text=True)
            files, hits, packs = look(t, icon)
            by = collections.Counter(k for k, _ in hits)
            print(f"{target}: tool exit {r.returncode}, {files} files, bundle {[(n.split('/')[-1], s) for n, s in packs]}, "
                  f"opens as art/sound: {len(hits)} {dict(by)}")
            for k, rel in hits[:8]:
                print(f"    {k}: {rel}")
            bad += bool(hits) or r.returncode != 0 or not files
    if not made:
        print(f"extract_probe: no package under {game_dir}", file=sys.stderr)
    return 1 if bad or not made else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
