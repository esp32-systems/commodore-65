#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      fetch6510.py
#       Purpose :   Fetches the start of each of SingleStepTests' 6502 files (they are 5MB
#                   each, the first few hundred tests are enough), as text for harness6510.c.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

import json,os,sys,urllib.request
from concurrent.futures import ThreadPoolExecutor

URL = "https://raw.githubusercontent.com/SingleStepTests/65x02/%s/6502/v1/%02x.json"
SIZE = 300000

def Fetch(version,opcode,directory):
    request = urllib.request.Request(URL % (version,opcode),headers = { "Range":"bytes=0-%d" % (SIZE - 1),"Accept-Encoding":"identity" })
    data = urllib.request.urlopen(request,timeout = 60).read(SIZE).decode("utf-8")
    whole = data[:data.rindex('"name"')].rstrip("{ \n\t\r").rstrip(", \n\t\r")      # Without the last, cut short.
    tests = json.loads(whole + "]")
    lines = []
    for t in tests:
        out = []
        for state in (t["initial"],t["final"]):
            out += [ state[r] for r in ("pc","s","a","x","y","p") ] + [ len(state["ram"]) ]
            for entry in state["ram"]: out += entry
        writes = [ c for c in t["cycles"] if c[2] == "write" ]
        out.append(len(writes))
        for c in writes: out += c[:2]
        lines.append(" ".join(str(int(n)) for n in out + [ len(t["cycles"]) ]))
    name = os.path.join(directory,"%02x.txt" % opcode)
    with open(name + ".new","w") as f: f.write("\n".join(lines) + "\n")
    os.rename(name + ".new",name)

version,directory = sys.argv[1:3]
os.makedirs(directory,exist_ok = True)
missing = [ op for op in range(256) if not os.path.exists(os.path.join(directory,"%02x.txt" % op)) ]
with ThreadPoolExecutor(8) as pool:
    list(pool.map(lambda op: Fetch(version,op,directory),missing))
