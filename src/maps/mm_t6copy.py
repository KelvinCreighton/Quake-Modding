"""mm_t6copy: a working copy of q3tourney6 ("The Very End of You") to mod.

The map itself is id Software's and is NOT in this repo. This script takes
q3tourney6 out of your own game/baseq3/pak0.pk3, turns it back into an
editable .map with q3map2, and applies our changes (see EDITS below).
src/build.sh then compiles it into mods/minimods/zz-t6copy.pk3, which git
ignores. Friends who join your game download that pk3 from you.

Run by src/build.sh as:  python3 mm_t6copy.py OUT.map OUT.levelshot
with the environment variables Q3MAP2 (q3map2 binary) and Q3FS (fs_basepath).
"""
import os
import struct
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

NAME = "mm_t6copy"
SOURCE = "q3tourney6"
HERE = os.path.dirname(os.path.abspath(__file__))
PAK0 = os.path.join(HERE, "..", "..", "game", "baseq3", "pak0.pk3")


def bake_models(bsp, text):
    """id's decorations (lamps, spotlights, teleporter, jets) only exist baked
    into the original map: the .md3 files were never shipped. Take those
    triangles out of the original map into an .obj in the build folder and
    put one misc_model in place of the 12 that can't be found."""
    d = bsp
    lump = lambda i: struct.unpack_from("<ii", d, 8 + i * 8)
    o, l = lump(1)
    shaders = [d[o + i * 72:o + i * 72 + 64].split(b"\0")[0].decode() for i in range(l // 72)]
    vo, _ = lump(10)
    io_, _ = lump(11)
    mo, _ = lump(7)
    first_surf, num_surf = struct.unpack_from("<2i", d, mo + 24)       # world model only
    so, _ = lump(13)
    lines, nv = ["# id's q3tourney6 decorations, rebuilt from your pak0 (never commit)"], 0
    for i in range(first_surf, first_surf + num_surf):
        f = struct.unpack_from("<12i", d, so + i * 104)
        shader, typ, fv, nverts, fi, nidx = f[0], f[2], f[3], f[4], f[5], f[6]
        if typ != 3 or not shaders[shader].lower().startswith("models/"):
            continue
        lines.append("usemtl " + shaders[shader])
        for k in range(nverts):
            v = struct.unpack_from("<10f", d, vo + (fv + k) * 44)
            lines.append("v %f %f %f" % v[0:3])
            lines.append("vt %f %f" % (v[3], 1.0 - v[4]))
            lines.append("vn %f %f %f" % v[7:10])
        idx = struct.unpack_from("<%di" % nidx, d, io_ + fi * 4)
        for k in range(0, nidx, 3):
            a, b, c = (nv + idx[k + j] + 1 for j in range(3))
            lines.append("f %d/%d/%d %d/%d/%d %d/%d/%d" % (a, a, a, c, c, c, b, b, b))
        nv += nverts
    folder = os.path.join(os.environ["Q3FS"], "minimods", "models", NAME)
    os.makedirs(folder, exist_ok=True)
    open(os.path.join(folder, "decorations.obj"), "w").write("\n".join(lines) + "\n")
    # drop the misc_models whose files don't exist, add one for the .obj
    text = re.sub(r'// entity \d+\n\{[^{}]*"classname" "misc_model"[^{}]*\}\n', "", text)
    return text + '{\n"classname" "misc_model"\n"origin" "0 0 0"\n"model" "models/%s/decorations.obj"\n}\n' % NAME


def edits(text):
    """Our changes to the map go here (none yet: an exact copy)."""
    return text


out_map, out_shot = sys.argv[1], sys.argv[2]
tmp = tempfile.mkdtemp()
try:
    with zipfile.ZipFile(PAK0) as z:
        with open(os.path.join(tmp, SOURCE + ".bsp"), "wb") as f:
            f.write(z.read("maps/%s.bsp" % SOURCE))
        with open(out_shot, "wb") as f:
            shot = [n for n in z.namelist() if n.lower() == "levelshots/%s.jpg" % SOURCE]
            f.write(z.read(shot[0]))
    subprocess.run([os.environ["Q3MAP2"], "-game", "quake3", "-fs_basepath", os.environ["Q3FS"],
                    "-convert", "-format", "map", os.path.join(tmp, SOURCE + ".bsp")],
                   check=True, stdout=subprocess.DEVNULL)
    text = open(os.path.join(tmp, SOURCE + "_converted.map"), encoding="latin1").read()
    text = bake_models(open(os.path.join(tmp, SOURCE + ".bsp"), "rb").read(), text)
finally:
    shutil.rmtree(tmp)
open(out_map, "w", encoding="latin1").write(edits(text))
