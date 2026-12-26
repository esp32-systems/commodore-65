#!/usr/bin/env python3
#
#       Relative files : BASIC makes them in a directory and in each kind of disk image, and something that uses
#       nothing of the emulator's reads them. Run it from anywhere, once build/c65 is built : it takes some seconds.
#
import concurrent.futures, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.normpath(os.path.join(HERE, "../../build/c65"))
QUIET = dict(os.environ, SDL_VIDEODRIVER = "dummy", SDL_AUDIODRIVER = "dummy")
failed = 0

def Check(what, right, seen = None):
    global failed
    print("{0:<62} : {1}".format(what, "right" if right else "WRONG {0}".format(seen)))
    if not right: failed += 1

def RunIt(options, frames, storage):
    with tempfile.TemporaryDirectory() as tmp:
        dump = os.path.join(tmp, "memory")
        subprocess.run([PROGRAM, "-storage", storage, "-headless", "-speed", "0", "-frames", str(frames), "-dump", dump,
                        *["-c65"], *options], env = QUIET, stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL, timeout = 90)
        memory = open(dump, "rb").read()
    def Character(c):
        c &= 0x7F
        return chr(c + 0x40) if c < 0x20 else chr(c) if c < 0x40 else chr(c + 0x20) if c < 0x60 else "."
    return memory, ["".join(Character(c) for c in memory[0x800 + r * 80:0x800 + r * 80 + 80]).rstrip() for r in range(25)]

def SideSectors(image, kind):
    """Read a relative file as the disk's format says, using nothing of the emulator's : its records, and what is wrong."""
    def Sectors(t): return 40 if kind == "d81" else [21, 19, 18, 17][sum((t - 1) % 35 + 1 > n for n in (17, 24, 30))]
    def Sector(t, s): at = (sum(Sectors(n) for n in range(1, t)) + s) * 256;return image[at:at + 256]
    wrong, used = [], set()
    def Use(t, s):
        if (t, s) in used: wrong.append("{0},{1} is used twice".format(t, s))
        used.add((t, s));return Sector(t, s)
    entry = None
    t, s = (40, 3) if kind == "d81" else (18, 1)
    while t:
        d = Sector(t, s)
        for i in range(0, 256, 32):
            if d[i + 2] == 0x84 and d[i + 5:i + 9] == b"DATA": entry = d[i:i + 32]
        t, s = d[0], d[1]
    if entry is None: return [], ["no closed REL file"]
    length = entry[0x17]
    chain, data, at = [], b"", (entry[3], entry[4])
    while at[0]:
        d = Use(*at);chain.append(at);at = (d[0], d[1])
        data += d[2:] if d[0] else d[2:d[1] + 1]
    t, s = entry[0x15], entry[0x16]
    groups = None
    if kind == "d81":
        d = Use(t, s)
        if d[2] != 0xFE: wrong.append("no super side sector")
        groups = [(d[i], d[i + 1]) for i in range(3, 255, 2) if d[i]]
        t, s = d[0], d[1]
    sides, found = [], []
    while t:
        d = Use(t, s);sides.append((t, s, d))
        end = 256 if d[0] else d[1] + 1
        found += [(d[i], d[i + 1]) for i in range(16, end, 2)]
        t, s = d[0], d[1]
    if found != chain: wrong.append("the side sectors have {0} sectors, and the chain {1}".format(len(found), len(chain)))
    for n, (t, s, d) in enumerate(sides):
        group = [x[:2] for x in sides[n - n % 6:n - n % 6 + 6]]
        if d[2] != n % 6 or d[3] != length: wrong.append("side sector {0}'s number or length".format(n))
        if [(d[i], d[i + 1]) for i in range(4, 16, 2) if d[i]] != group: wrong.append("side sector {0}'s group".format(n))
    if groups is not None and groups != [x[:2] for x in sides[::6]]: wrong.append("the groups")
    if entry[30] + entry[31] * 256 != len(used): wrong.append("the size : {0}, not {1}".format(entry[30] + entry[31] * 256, len(used)))
    for t, s in used:                                                           # Is each marked as used ?
        if kind == "d81": m = Sector(40, 1 if t <= 40 else 2);i = 0x11 + 6 * ((t - 1) % 40)
        elif t <= 35: m = Sector(18, 0);i = 5 + 4 * (t - 1)
        else: m = Sector(53, 0);i = 3 * (t - 36)
        if m[i + s // 8] >> (s & 7) & 1: wrong.append("{0},{1} is free in the map".format(t, s))
    if kind == "d81": free, all = sum(Sector(40, n)[0x10 + 6 * i] for n in (1, 2) for i in range(40) if (n, i) != (1, 39)), 79 * 40
    else:
        m = Sector(18, 0)
        free, all = sum(m[4 + 4 * i] for i in range(35) if i != 17), 664
        if kind == "d71": free, all = free + sum(m[0xDD + i] for i in range(35) if i != 17), 1328
    if free + len(used) != all: wrong.append("{0} sectors are lost".format(all - free - len(used)))
    return [data[i:i + length] for i in range(0, len(data) - length + 1, length)], wrong

def OneRelative(kind, size, length, order):
    """BASIC makes a file, writes these records in this order, reads them backwards, and changes part of one."""
    with tempfile.TemporaryDirectory() as tmp:
        if size: open(os.path.join(tmp, "disk." + kind), "wb").write(bytes(size))
        where = ["-8", "disk." + kind] if size else []
        last, middle = max(order), order[1]
        def Go(n, at = 1): return "N={0}:P={1}:GOSUB90".format(n, at)
        lines = ["1 DATA " + ",".join(str(n) for n in order),
                 "2 OPEN15,8,15" + (':PRINT#15,"N:TEST,AB"' if size else ""),
                 '3 OPEN2,8,2,"DATA,L,"+CHR$({0})'.format(length),
                 '4 P=1:FORI=1TO{0}:READN:GOSUB90:PRINT#2,"REC"N:NEXT'.format(len(order)),
                 '5 {0}:PRINT#2,"PART"'.format(Go(middle, 11)),
                 '6 CLOSE2:OPEN2,8,2,"DATA"',
                 "7 {0}:INPUT#2,A$:PRINTA$".format(Go(order[2])),
                 "8 {0}:INPUT#2,A$:PRINTA$".format(Go(last)),
                 "9 {0}:INPUT#2,A$:PRINTA$;".format(Go(middle, 11)),
                 "10 {0}:INPUT#15,A,B$:PRINTA;B$".format(Go(60000)),
                 "11 {0}:INPUT#15,A:PRINTA".format(Go(1, length + 1)),
                 "12 CLOSE2:CLOSE15:END",
                 '90 H=INT(N/256):PRINT#15,"P"CHR$(98)CHR$(N-H*256)CHR$(H)CHR$(P):RETURN']
        typed = "".join(l + "\\n" for l in lines) + "SCNCLR\\nRUN\\n"
        _, screen = RunIt(where + ["-type", typed.lower()], 9000, tmp)
        fits = max(order) * length / 254 * 2.1 < (size or 9999999) // 256
        typed = 'OPEN15,8,15,"C:COPY=DATA"\\nINPUT#15,A\\n' if not fits else \
                'OPEN15,8,15,"C:COPY=DATA"\\nPRINT#15,"S:DATA"\\nPRINT#15,"R:DATA=COPY"\\nCLOSE15\\n'
        copied = "".join(RunIt(where + ["-type", (typed + "SCNCLR:PRINTDS\\nDIRECTORY\\n").lower()], 4000, tmp)[1]) # Copied, and the copy is looked at
        name = "disk." + kind if size else "data.rel"
        path = os.path.join(tmp, name)
        content = open(path, "rb").read() if os.path.exists(path) else b""
        if size: records, wrong = SideSectors(content, kind)
        else: records, wrong = [content[i:i + length] for i in range(1, len(content), length)], [] if content[:1] == bytes([length]) else ["its length"]
        for n in order:
            want = b"REC " + str(n).encode() + b" \r"
            if n == middle: want = want.ljust(10, b"\0") + b"PART\r"
            if len(records) < n or records[n - 1] != want.ljust(length, b"\0"): wrong.append("record {0} : {1}".format(n, records[n - 1:n]))
        empty = b"\xff".ljust(length, b"\0")
        others = [n for n in range(1, len(records) + 1) if n not in order and records[n - 1] != empty]
        if others: wrong.append("records {0} aren't empty".format(others[:5]))
        if not fits and '"COPY"' in copied: wrong.append("half a copy was left")
        if copied.count('"DATA"') != 1: wrong.append("the directory : " + copied)
        return screen, wrong, order

def Relative():
    kinds = (("directory", 0, 50, (300, 1, 150, 299, 5, 6)), ("d64", 174848, 50, (300, 1, 150, 299, 5, 6)), ("d64", 174848, 254, (600, 3, 121, 599)),
             ("d71", 349696, 127, (1400, 2, 700, 1399)), ("d81", 819200, 200, (3000, 7, 2000, 2999)), ("d81", 819200, 33, (40, 2, 8, 41)))
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for (kind, _, length, _), (screen, wrong, order) in zip(kinds, pool.map(lambda k: OneRelative(*k), kinds)):
            what = "Relative files : {0}, records of {1}".format(kind, length)
            Check(what + ", what was written", not wrong, wrong)
            text = [l.strip() for l in screen if l.strip()]
            seen = [i for i, l in enumerate(text) if l == "REC {0}".format(order[2])]
            Check(what + ", what was read", bool(seen) and text[seen[0] + 1:seen[0] + 4] == ["REC {0}".format(max(order)), "PART 50 RECORD NOT PRESENT", "51"], text)

Relative()
print("relative : {0} failed".format(failed))
sys.exit(1 if failed else 0)
