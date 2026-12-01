#!/usr/bin/env python3
"""Name the 'differs:' lines of a --rewind-test log. usage: sym.py <sotn> <log>"""
import bisect, re, subprocess, sys

syms = []
dstart = 0
for l in subprocess.run(["nm", "-n", sys.argv[1]], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) == 3 and p[2] == "__data_start":
        dstart = int(p[0], 16)
    if len(p) == 3 and p[1] in "bBdD":
        syms.append((int(p[0], 16), p[2]))
addr = {n: a for a, n in syms}
keys = [a for a, _ in syms]
seen = {}
for l in open(sys.argv[2], errors="replace"):
    m = re.search(r"differs: (\S+) (\S+)\+0x([0-9A-F]+)", l)
    if not m:
        continue
    name, sect, off = m.group(1), m.group(2), int(m.group(3), 16)
    if sect == "port":
        seen[name] = seen.get(name, 0) + 1
        continue
    if name == "image":
        org = dstart
    elif name == "core":
        org = addr["g_RewindBssLo" if sect == "bss" else "g_RewindDataLo"]
    else:
        org = addr["psyzovl_%s_%s_begin" % (name, sect)]
    i = bisect.bisect_right(keys, org + off) - 1
    k = "%s+0x%X" % (syms[i][1], org + off - syms[i][0])
    if name == "image":
        k = "outside: " + syms[i][1]
    seen[k] = seen.get(k, 0) + 1
for k, n in seen.items():
    print(n, k)
