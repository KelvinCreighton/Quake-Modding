"""Print a hash of a .map's geometry: every brush and curve, every brush
entity, and every light. Items, spawn points and other point entities are
left out, so src/build.sh can tell when a quick entity-only update is enough."""
import hashlib
import re
import sys

text = open(sys.argv[1], encoding="latin1").read()
h = hashlib.sha256()
depth, block, keep = 0, [], False
for ln in text.split("\n"):
    st = ln.strip()
    if st.startswith("//") or not st:
        continue
    if st == "{":
        depth += 1
    elif st == "}":
        depth -= 1
    block.append(st)
    if depth >= 2:
        keep = True                                   # has brushes
    if re.match(r'"classname" "(light|worldspawn)', st):
        keep = True
    if depth == 0 and block:
        if keep:
            h.update("\n".join(block).encode("latin1"))
        block, keep = [], False
print(h.hexdigest())
