#!/usr/bin/env python3
"""Makes a Windows installer (.msi) of one exported Windows game folder (docs/EXPORT.md).

    tools/packaging/make_msi.py --folder dist/export/windows/chaos_buddies --game chaos_buddies \\
        --title "Chaos Buddies" --version 2026-11-25 --out dist/export/msi/chaos_buddies-2026-11-25.msi

What the installer does on the friend's PC: installs for the person who runs it (no administrator needed) into
%LOCALAPPDATA%\\Programs\\<title>, puts a shortcut in the Start menu and on the desktop, and shows up in "Apps &
features" so it uninstalls like any program. Double-click the .msi; `msiexec /i game.msi /qn` installs silently;
`msiexec /i game.msi INSTALLDIR=C:\\Where /qn` installs somewhere else; `msiexec /x game.msi /qn` removes it.

The tool is wixl (msitools, LGPL-2.1-or-later), which writes .msi files on Linux from a WiX-style description. It is a
build tool: nothing of it goes into the installer. It runs in the container of build-setup/docker/msi.Dockerfile
(docker build -t kke-build-msi -f build-setup/docker/msi.Dockerfile build-setup/docker), or directly when wixl is
installed. Chosen over NSIS because the result is a real Windows Installer package (.msi) with the standard uninstall
entry; NSIS (tools/packaging/windows_setup.nsi) stays for the engine's own setup .exe.
"""
import argparse
import hashlib
import re
import shutil
import subprocess
import sys
import uuid
from pathlib import Path
from xml.sax.saxutils import quoteattr

NAMESPACE = uuid.UUID("5d2c0b64-3f1e-4c71-9b0b-6d4b1f0d7a11")  # fixed: the same file gets the same component id every time


def ident(prefix, text):
    return prefix + hashlib.sha1(text.encode()).hexdigest()[:20]


def msi_version(version):
    """Windows Installer wants numbers: 1.<month>.<day> from a date-like version (2026-11-25), else 1.0.0."""
    m = re.search(r"(\d{4})-?(\d{2})-?(\d{2})", version)
    return f"1.{int(m.group(2)) * 100 + int(m.group(3))}.0" if m else "1.0.0"


def write_wxs(folder, game, title, version, wxs):
    files = sorted(p for p in folder.rglob("*") if p.is_file())
    dirs = {Path("."): "INSTALLDIR"}
    for p in files:
        d = p.parent.relative_to(folder)
        for i in range(len(d.parts)):
            sub = Path(*d.parts[: i + 1])
            dirs.setdefault(sub, ident("D_", sub.as_posix()))
    tree = {}
    for d in dirs:
        tree.setdefault(d.parent if d != Path(".") else None, []).append(d)
    exe = f"{game}.exe"
    comps = []
    out = ['<?xml version="1.0" encoding="utf-8"?>', '<Wix xmlns="http://schemas.microsoft.com/wix/2006/wi">']
    out.append(f'  <Product Id="*" Name={quoteattr(title)} Language="1033" Version="{msi_version(version)}" Manufacturer="Kreative Kompas" '
               f'UpgradeCode="{uuid.uuid5(NAMESPACE, game)}">')
    out.append(f'    <Package Description={quoteattr(title + " " + version)} InstallerVersion="200" Compressed="yes" InstallScope="perUser"/>')
    out.append('    <Media Id="1" Cabinet="game.cab" EmbedCab="yes"/>')
    out.append('    <Directory Id="TARGETDIR" Name="SourceDir">')
    out.append('      <Directory Id="LocalAppDataFolder"><Directory Id="ProgramsDir" Name="Programs">')

    def emit(d, depth):
        pad = "  " * (depth + 4)
        name = quoteattr(title if d == Path(".") else d.name)
        out.append(f'{pad}<Directory Id="{dirs[d]}" Name={name}>')
        for p in files:
            if p.parent.relative_to(folder) != d:
                continue
            rel = p.relative_to(folder).as_posix()
            cid, fid = ident("C_", rel), ident("F_", rel)
            comps.append(cid)
            out.append(f'{pad}  <Component Id="{cid}" Guid="{uuid.uuid5(NAMESPACE, game + "/" + rel)}">')
            out.append(f'{pad}    <File Id="{fid}" Name={quoteattr(p.name)} Source={quoteattr("$(var.SourceDir)/" + rel)} KeyPath="yes">')
            if rel == exe:
                out.append(f'{pad}      <Shortcut Id="StartMenuShortcut" Directory="ProgramMenuFolder" Name={quoteattr(title)} WorkingDirectory="INSTALLDIR" Advertise="no"/>')
                out.append(f'{pad}      <Shortcut Id="DesktopShortcut" Directory="DesktopFolder" Name={quoteattr(title)} WorkingDirectory="INSTALLDIR" Advertise="no"/>')
            out.append(f"{pad}    </File>")
            out.append(f"{pad}  </Component>")
        for sub in sorted(tree.get(d, [])):
            emit(sub, depth + 1)
        out.append(f"{pad}</Directory>")

    emit(Path("."), 0)
    out.append("      </Directory></Directory>")
    out.append('      <Directory Id="ProgramMenuFolder"/>')
    out.append('      <Directory Id="DesktopFolder"/>')
    out.append("    </Directory>")
    out.append('    <Feature Id="Main" Title="The game" Level="1">')
    out += [f'      <ComponentRef Id="{c}"/>' for c in comps]
    out.append("    </Feature>")
    out.append("  </Product>")
    out.append("</Wix>")
    wxs.write_text("\n".join(out) + "\n", encoding="utf-8")
    return len(files)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--folder", required=True, help="the exported Windows folder (it holds <game>.exe)")
    ap.add_argument("--game", required=True)
    ap.add_argument("--title", required=True, help="the name people see: Start menu, Apps & features")
    ap.add_argument("--version", default="dev")
    ap.add_argument("--out", required=True, help="the .msi to write")
    a = ap.parse_args(argv)
    folder, out = Path(a.folder).resolve(), Path(a.out).resolve()
    if not (folder / f"{a.game}.exe").is_file():
        sys.exit(f"make_msi: {folder} holds no {a.game}.exe: export the game for Windows first")
    out.parent.mkdir(parents=True, exist_ok=True)
    work = out.parent / f".msi-{a.game}"
    work.mkdir(exist_ok=True)
    wxs = work / f"{a.game}.wxs"
    n = write_wxs(folder, a.game, a.title, a.version, wxs)
    print(f"make_msi: {n} files, writing {out.name}", flush=True)
    if shutil.which("wixl"):
        cmd = ["wixl", "-D", f"SourceDir={folder}", "-o", str(out), str(wxs)]
    else:
        if not shutil.which("docker"):
            sys.exit("make_msi: no wixl and no docker: install msitools, or docker (build-setup/docker/msi.Dockerfile)")
        cmd = ["docker", "run", "--rm", "-v", f"{folder}:/in:ro", "-v", f"{out.parent}:/out", "-w", "/out", "kke-build-msi",
               "wixl", "-D", "SourceDir=/in", "-o", f"/out/{out.name}", f"/out/{wxs.relative_to(out.parent).as_posix()}"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0 or not out.is_file():
        odd = sorted({n for n in (a.title, a.game, *(p.name for p in folder.rglob("*"))) if not n.isascii()})
        why = (f"the installer tool (wixl) cannot pack some names with letters outside plain English (it stops on, for example, "
               f"Japanese letters after a space). Names here: {', '.join(odd[:5])}. Send the .zip instead, or rename.\n") if odd else ""
        sys.exit(f"make_msi: wixl failed (exit {r.returncode}):\n" + why + (r.stdout + r.stderr)[-1500:])
    shutil.rmtree(work, ignore_errors=True)
    print(f"make_msi: {out} ({out.stat().st_size // (1024 * 1024)} MB)", flush=True)


if __name__ == "__main__":
    main()
