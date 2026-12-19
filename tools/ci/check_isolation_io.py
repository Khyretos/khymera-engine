#!/usr/bin/env python3
"""check_isolation_io.py: reads and writes that go round khy::isolation (Known mistake 48, G913).

The rules of the C++ tests Isolation.NoRawReadersOrOpenSettingsInGamesAndDemos and
IsolationWrites.NoRawWritersInTheEditor (tests/test_isolation.cpp), without a build: the cloud threads have no
compiler, so a raw reader or writer only showed up in the PC gate's test run, a gate round later. This finds the
same lines in a second, file:line each.

    python3 tools/ci/check_isolation_io.py [--root DIR]   # exit 1 when a line is flagged

  - games/ and demos/ (.cpp, .h): a raw read (std::ifstream, fopen "r"), not khy::isolation::ifstream; an asset-folder
    setting (getenv("KHY_SYNTY_DIR") and the like) read on a line that doesn't ask khy::isolatedProject;
  - games/ and demos/: a raw write (std::ofstream, fopen "w"/"a", std::filesystem rename/copy/create_directories),
    not khy::isolation::ofstream / makeFolders / rename / copyFile (a game never arms the write guard, so these
    behave as before; an editor that runs the game's code does);
  - the editor's panels (engine/src/modules/Editor*.cpp) and the files it saves (the list is read from the C++ test,
    so the two never differ): a raw write, or a picture written (stbi_write_) on a line without checkWrite.
A line that does it on purpose says "R7 allowed" and why (the player's own save, a file named on the command line or
in a setting), as the C++ tests allow. Text after // is not read.
"""
import argparse
import os
import re
import sys

RAW_READ = re.compile(r'std::ifstream|fopen\s*\([^;]*"r')
SETTING = re.compile(r'getenv\("KHY_(ASSETS|ANIMATIONS|SYNTY|MIXAMO|UNITY|UNITY_STORE|SPRITES|SOUNDS|KITS|ASSET)_(DIR|ROOT)"\)')
RAW_WRITE = re.compile(r'(std::ofstream|fopen\s*\([^;]*"[wa]|(fs|std::filesystem)::(rename|copy_file|copy|create_directories)\s*\()')
TEST_FILE = os.path.join("tests", "test_isolation.cpp")
SKIP_DIRS = {"third_party", "build", "node_modules", ".git", "generated"}


def code_of(line):
    """The line up to its // comment, as the C++ tests read it."""
    at = line.find("//")
    return line if at < 0 else line[:at]


def source_files(top):
    for folder, dirs, files in os.walk(top):
        dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS and not d.startswith("."))
        for name in sorted(files):
            if name.endswith((".cpp", ".h")):
                yield os.path.join(folder, name)


def lines_of(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().splitlines()


def editor_files(root):
    """The editor's files as IsolationWrites.NoRawWritersInTheEditor lists them, read from that test."""
    with open(os.path.join(root, TEST_FILE), encoding="utf-8") as f:
        text = f.read()
    start = text.find("TEST(IsolationWrites, NoRawWritersInTheEditor)")
    if start < 0:
        raise ValueError(TEST_FILE + ": IsolationWrites.NoRawWritersInTheEditor not found")
    end = text.find("\nTEST(", start + 1)
    body = text[start:end if end > 0 else len(text)]
    savers = re.search(r"for \(const char\* saver : \{(.*?)\}\)", body, re.S)
    if not savers:
        raise ValueError(TEST_FILE + ": the list of the editor's savers was not found")
    names = re.findall(r'"([^"]+\.cpp)"', savers.group(1))
    skip = set(re.findall(r'n != "([^"]+)"', body))
    src = os.path.join(root, "engine", "src")
    files = [os.path.join(src, n) for n in names]
    files += [os.path.join(src, "modules", n) for n in re.findall(r'push_back\(src / "modules" / "([^"]+)"\)', body)]
    modules = os.path.join(src, "modules")
    for n in sorted(os.listdir(modules)):
        if n.startswith("Editor") and n.endswith(".cpp") and n not in skip:
            files.append(os.path.join(modules, n))
    return files


def check(root):
    """The flagged lines, 'path:line: why: text', and how many files were read."""
    found = []
    looked = 0
    rel = lambda p: os.path.relpath(p, root).replace(os.sep, "/")
    for top in ("games", "demos"):
        for path in source_files(os.path.join(root, top)):
            looked += 1
            for n, line in enumerate(lines_of(path), 1):
                if "R7 allowed" in line:
                    continue
                code = code_of(line)
                if RAW_READ.search(code):
                    found.append("%s:%d: a raw read, use khy::isolation::ifstream: %s" % (rel(path), n, line.strip()))
                if SETTING.search(code) and "isolatedProject" not in code:
                    found.append("%s:%d: an asset setting read while isolated (ask khy::isolatedProject): %s" % (rel(path), n, line.strip()))
                if RAW_WRITE.search(code):
                    found.append("%s:%d: a raw write, use khy::isolation (ofstream, makeFolders, rename, copyFile): %s" % (rel(path), n, line.strip()))
    for path in editor_files(root):
        if not os.path.isfile(path):
            found.append("%s: listed in %s but not there" % (rel(path), TEST_FILE))
            continue
        looked += 1
        for n, line in enumerate(lines_of(path), 1):
            if "R7 allowed" in line:
                continue
            code = code_of(line)
            if RAW_WRITE.search(code):
                found.append("%s:%d: a raw write in the editor, use khy::isolation (ofstream, makeFolders, checkWrite): %s" % (rel(path), n, line.strip()))
            if "stbi_write_" in code and "checkWrite" not in code:
                found.append("%s:%d: a picture written without isolation::checkWrite: %s" % (rel(path), n, line.strip()))
    return found, looked


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")))
    args = ap.parse_args(argv)
    try:
        found, looked = check(args.root)
    except (OSError, ValueError) as e:
        print("check_isolation_io: " + str(e))
        return 2
    for f in found:
        print(f)
    if found:
        print("check_isolation_io: %d line(s) read or write round khy::isolation (docs/ISOLATION.md; on purpose: say "
              "\"R7 allowed\" and why on the line)" % len(found))
        return 1
    print("check_isolation_io: OK, %d files" % looked)
    return 0


if __name__ == "__main__":
    sys.exit(main())
