"""Pack a folder into a .pk3 (a zip file Quake 3 can read).

    python3 pack.py OUTPUT.pk3 FOLDER [FOLDER ...]

Files from later folders replace files with the same path from earlier ones.
Timestamps are fixed so packing the same files gives an identical .pk3.
"""
import os
import sys
import zipfile

out, folders = sys.argv[1], sys.argv[2:]
files = {}
for folder in folders:
    for root, _, names in os.walk(folder):
        for name in names:
            path = os.path.join(root, name)
            rel = os.path.relpath(path, folder).replace(os.sep, "/")
            if name.endswith((".md", "~")) or name.startswith("."):
                continue
            files[rel] = path

tmp = out + ".tmp"
with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as z:
    for rel in sorted(files):
        info = zipfile.ZipInfo(rel, date_time=(2000, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = 0o644 << 16
        with open(files[rel], "rb") as f:
            z.writestr(info, f.read())
os.replace(tmp, out)
for rel in sorted(files):
    print("  " + rel)
