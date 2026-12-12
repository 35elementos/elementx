#!/usr/bin/env python3
"""List i18n keys present in english.yaml but missing from a translation."""
import re, sys, pathlib
d = pathlib.Path(__file__).resolve().parent.parent / "lib/I18n/translations"
def keys(p):
    return [m.group(1) for l in p.read_text(encoding="utf-8").splitlines()
            if (m := re.match(r'^(STR_[A-Z0-9_]+):', l))]
en = keys(d / "english.yaml")
for name in (sys.argv[1:] or ["portuguese-BR", "portuguese-PT"]):
    have = set(keys(d / f"{name}.yaml"))
    miss = [k for k in en if k not in have]
    print(f"{name}: {len(miss)} missing")
    if "-v" in sys.argv: print("\n".join(miss))
