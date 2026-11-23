#!/usr/bin/env python3
"""Makes a folder of many small files, for checking that the editor's long lists stay smooth (task 113).

    tools/editor/big_folder.py <project folder> [count]

Writes <project>/assets/big_folder/file_0000.txt ... (default 3000 files, a few bytes each) so the Files view and the
asset browser have thousands of rows. Delete the folder afterwards. Nothing else in the project is touched.
"""
import pathlib
import sys


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    project = pathlib.Path(sys.argv[1])
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 3000
    if not project.is_dir():
        print(f"no such project folder: {project}")
        return 1
    out = project / "assets" / "big_folder"
    out.mkdir(parents=True, exist_ok=True)
    for i in range(count):
        (out / f"file_{i:04d}.txt").write_text(f"row {i}\n")
    print(f"wrote {count} files to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
