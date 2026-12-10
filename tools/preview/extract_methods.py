#!/usr/bin/env python3
"""Build-time extraction of real firmware drawing methods from activity sources.

Usage: extract_methods.py <src.cpp> <out.cpp> <Class> <keep1,keep2,...>

Copies the source's #includes, namespaces and the kept methods VERBATIM, and
replaces the bodies of every other `void Class::method(...)` with an empty
stub, so the activity's draw code compiles on the host without dragging in the
activity's I/O, network and library-index code. The firmware sources are not
modified.
"""
import re, sys

src, out, cls, keep = sys.argv[1], sys.argv[2], sys.argv[3], set(sys.argv[4].split(","))
lines = open(src, encoding="utf-8").read().split("\n")
res = []
i = 0
sig_re = re.compile(r"^(void|bool|int|static [\w:<>]+|[\w:<>]+)\s+" + re.escape(cls) + r"::(\w+)\(")
while i < len(lines):
    line = lines[i]
    m = sig_re.match(line)
    if not m:
        res.append(line)
        i += 1
        continue
    name = m.group(2)
    j = i
    while "{" not in lines[j]:
        j += 1
    k = j
    if not lines[j].rstrip().endswith("}"):
        while lines[k] != "}":
            k += 1
    if name in keep:
        res.extend(lines[i:k + 1])
    else:
        ret = m.group(1)
        sig = " ".join(l.strip() for l in lines[i:j + 1])
        sig = sig[: sig.rindex("{")]
        body = "{ return {}; }" if ret not in ("void",) else "{}"
        if ret == "bool": body = "{ return false; }"
        if ret == "int": body = "{ return 0; }"
        res.append(sig + body)
    i = k + 1
open(out, "w", encoding="utf-8").write("\n".join(res) + "\n")
