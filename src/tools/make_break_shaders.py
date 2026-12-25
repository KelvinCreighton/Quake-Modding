#!/usr/bin/env python3
"""The textures of broken parts of a map (see shatter.cpp and cg_break.c).

  make_break_shaders.py MAPNAME NAMES.txt PAK0 OUR_SHADERS OUTPUT.shader

The engine lights the map with "lightmaps", which only work on the map itself.
Broken parts have their light in the corners of the polygons instead. So every
shader the map uses gets a twin, break/MAPNAME/NUMBER, where the lightmap is
replaced by that. Made from id's shaders: never commit the result."""
import re
import sys
import zipfile

INSIDE = "textures/base_wall/concrete.tga"      # what the map is made of inside


SHINE = 0.35


def shaders(text):
    """-> {name: [lines or stages (lists of lines)]}"""
    text = re.sub(r"//[^\n]*", "", text.replace("\r", "\n"))
    tokens = [l.strip() for l in re.sub(r"([{}])", r"\n\1\n", text).split("\n") if l.strip()]
    out, name, depth, body, stage = {}, None, 0, [], []
    for t in tokens:
        if t == "{":
            depth += 1
            if depth == 1:
                body = []
            else:
                stage = []
        elif t == "}":
            depth -= 1
            if depth == 0:
                out.setdefault(name.lower(), body)
            else:
                body.append(stage)
        elif depth == 0:
            name = t
        elif depth == 1:
            body.append(t)
        else:
            stage.append(t)
    return out


def has(stage, *words):
    return any(w in l.lower() for l in stage for w in words)


def twin(body):
    stages, lines = [], ["cull disable"]
    for s in body:
        if not isinstance(s, list):
            continue                            # settings of the map compiler, deforms and so on
        if has(s, "tcgen environment"):         # a reflection: an even grey instead
            glow = "rgbGen const ( 0.1 0.1 0.1 )" if any(re.search(r"(?i)blendfunc\s+(gl_one\s+gl_one|add)", l) for l in s) \
                else "rgbGen const ( 0.35 0.35 0.35 )"
            s = ["map $whiteimage"] + [l for l in s if l.lower().startswith("blendfunc")] + [glow]
        shine = has(s, "lightingspecular")      # depends on where you look from: take the average
        s = [l for l in s if not l.lower().startswith(("depthfunc", "alphagen"))]
        if shine:
            s.append("alphaGen const %g" % SHINE)
        if has(s, "$lightmap"):
            s = [l for l in s if not l.lower().startswith(("rgbgen", "tcgen", "map"))]
            s = ["map $whiteimage", "rgbGen vertex"] + s
        # needs the direction of a surface, and polygons don't have that
        s = [l for l in s if not l.lower().startswith("tcgen")]
        stages.append(s)
    for s in stages:
        for i, l in enumerate(s):
            if "one_minus_dst_alpha" in l.lower():
                s[i] = "blendFunc filter"       # only works with alpha on the screen
    if stages and not has(stages[0], "gl_one gl_one", "add") and has(stages[0], "blendfunc"):
        stages[0] = [l for l in stages[0] if not l.lower().startswith("blendfunc")]
    for s in stages:
        lines += ["{"] + ["\t" + l for l in s] + ["}"]
    return lines


mapname, names, pak0, ours, out = sys.argv[1:6]
known = {}
with zipfile.ZipFile(pak0) as z:
    for n in sorted(z.namelist()):
        if n.lower().endswith(".shader"):
            for k, v in shaders(z.read(n).decode("latin1")).items():
                known.setdefault(k, v)
known.update(shaders(open(ours, encoding="latin1").read()))
with open(out, "w") as f:
    for i, name in enumerate(open(names).read().split("\n")[:-1]):
        body = known.get(name.lower())
        if name == "inside":
            lines = ["cull disable", "{", "\tmap " + INSIDE, "\trgbGen vertex", "}"]
        elif body and any(isinstance(s, list) for s in body):
            lines = twin(body)
        else:
            lines = ["cull disable", "{", "\tmap %s.tga" % name, "\trgbGen vertex", "}"]
        f.write("break/%s/%d\n{\n" % (mapname, i) + "".join("\t%s\n" % l for l in lines) + "}\n\n")
