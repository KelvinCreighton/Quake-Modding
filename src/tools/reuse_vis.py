#!/usr/bin/env python3
"""Copy the visibility data of an earlier compile into a new .bsp.

  reuse_vis.py OLD.bsp OLD.prt NEW.bsp NEW.prt

The vis step (what can be seen from where) can take 15 minutes. Its only input
is the .prt file, and "detail" brushes don't change that. If the old and new
.prt are exactly the same (and so are the areas of the map they talk about),
the result is too. Exit code 0 = copied, 1 = not possible, run vis as usual."""
import struct
import sys

LEAFS, VIS = 4, 16


def lump(d, i):
    o, l = struct.unpack_from("<ii", d, 8 + 8 * i)
    return d[o:o + l]


def leafs(d):
    """cluster, area and bounds of every leaf"""
    l = lump(d, LEAFS)
    return [l[k:k + 32] for k in range(0, len(l), 48)]


try:
    old, old_prt, new, new_prt = (open(p, "rb").read() for p in sys.argv[1:5])
except FileNotFoundError:
    sys.exit(1)
vis = lump(old, VIS)
if len(vis) <= 8 or old_prt != new_prt or leafs(old) != leafs(new):
    sys.exit(1)
new = bytearray(new)
new += b"\0" * (-len(new) % 4)
struct.pack_into("<ii", new, 8 + 8 * VIS, len(new), len(vis))
open(sys.argv[3], "wb").write(new + vis)
print("Visibility reused from the last compile (%d bytes)" % len(vis))
