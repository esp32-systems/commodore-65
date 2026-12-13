#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      t64tod64.py
#       Purpose :   Convert a T64 tape image to a D64 disk image.
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       t64tod64.py <file.t64> [file.d64] [-n name] [-i id]
#
#       Every file in the tape image goes onto a new 35 track D64, as a PRG (or the type the
#       T64 gives), in the T64's order. The disk is named as the tape (or -n), with id 01
#       (or -i). The D64 is the T64's name with .d64 if it isn't given.
#
#       Many T64s have a wrong end address in their entries : a file's length is taken from
#       where the next file starts in the T64 (or the T64's end) when the end address says
#       more than is there, as VICE does.
#
#       Files are put where a 1541 would put them : out from track 18, every 10th sector.
#
# *******************************************************************************************
# *******************************************************************************************

import os,sys,argparse

TRACKS = 35

def Sectors(track):                                                             # Sectors on a track
    return 21 if track <= 17 else 19 if track <= 24 else 18 if track <= 30 else 17

def Offset(track,sector):                                                       # Where a sector is
    return (sum(Sectors(t) for t in range(1,track)) + sector) * 256

# *******************************************************************************************
#
#                                       The tape image
#
# *******************************************************************************************

class TapeError(Exception):
    pass

def ReadT64(data):
    """The tape's name, and its files : (name, 1541 type, data with its load address)."""
    if len(data) < 64 or not data[:32].upper().startswith((b"C64",b"C64S")):
        raise TapeError("not a T64 file")
    entries = data[0x22] | (data[0x23] << 8)
    tapeName = data[0x28:0x40].rstrip(b" \0")
    found = []
    for n in range(max(entries,1)):
        e = data[0x40 + n * 32:0x60 + n * 32]
        if len(e) < 32 or e[0] == 0:                                            # (Not used.)
            continue
        start,end = e[2] | (e[3] << 8),e[4] | (e[5] << 8)
        offset = e[8] | (e[9] << 8) | (e[10] << 16) | (e[11] << 24)
        kind = e[1] if e[1] & 0x80 else 0x82                                    # (Often 0 or 1 : a PRG.)
        name = e[16:32].rstrip(b" \0") or b"FILE"
        found.append([name,kind,start,end,offset])
    if not found:
        raise TapeError("no files in the T64")
    files = []
    offsets = sorted(f[4] for f in found) + [len(data)]
    for name,kind,start,end,offset in found:
        there = offsets[offsets.index(offset) + 1] - offset                     # Up to the next file, or the end
        length = (end - start) & 0xFFFF
        if length == 0 or length > there:
            length = there
        body = data[offset:offset+length]
        files.append((name,kind,bytes([start & 0xFF,start >> 8]) + body))
    return tapeName,files

# *******************************************************************************************
#
#                                       The disk image
#
# *******************************************************************************************

class D64:
    def __init__(self,name,ident):
        self.image = bytearray(Offset(TRACKS + 1,0))
        self.free = { t:set(range(Sectors(t))) for t in range(1,TRACKS + 1) }
        self.free[18] -= { 0 }
        self.name,self.ident = name,ident
        self.directory = []                                                     # (type, track, sector, name, blocks)

    def _Next(self,track,sector):                                               # A free sector : this track, 10 on,
        count = Sectors(track)                                                  # or the next free one after it.
        for step in range(count):
            s = (sector + step) % count
            if s in self.free[track]:
                return s
        return None

    def _Tracks(self):                                                          # Out from 18 : 17, 19, 16, 20 ...
        order = []
        for d in range(1,TRACKS):
            for t in (18 - d,18 + d):
                if 1 <= t <= TRACKS:
                    order.append(t)
        return order

    def AddFile(self,name,kind,data):
        if len(self.directory) >= 144:
            raise TapeError("too many files for a D64")
        chunks = [data[i:i+254] for i in range(0,len(data),254)] or [b""]
        sectors = []
        tracks = [t for t in self._Tracks() if self.free[t]]
        sector = 0
        for _ in chunks:
            while tracks and not self.free[tracks[0]]:
                tracks.pop(0);sector = 0
            if not tracks:
                raise TapeError("the files don't fit on a D64")
            track = tracks[0]
            sector = self._Next(track,sector)
            self.free[track].remove(sector)
            sectors.append((track,sector))
            sector = (sector + 10) % Sectors(track)
        for i,chunk in enumerate(chunks):
            track,sector = sectors[i]
            p = Offset(track,sector)
            if i + 1 < len(chunks):
                self.image[p:p+2] = bytes(sectors[i + 1])
            else:
                self.image[p:p+2] = bytes([0,len(chunk) + 1])                   # The last : its last byte's position
            self.image[p+2:p+2+len(chunk)] = chunk
        self.directory.append((kind,sectors[0][0],sectors[0][1],name,len(chunks)))

    def _Name(self,text,size = 16):                                             # Padded with $A0
        return text[:size] + bytes([0xA0]) * (size - len(text[:size]))

    def Build(self):
        dirSectors = []                                                         # The directory : 18/1, every 3rd
        needed = max(1,(len(self.directory) + 7) // 8)
        sector = 1
        for _ in range(needed):
            sector = self._Next(18,sector)
            self.free[18].remove(sector)
            dirSectors.append(sector)
            sector = (sector + 3) % Sectors(18)
        for n,s in enumerate(dirSectors):
            p = Offset(18,s)
            self.image[p:p+2] = bytes([18,dirSectors[n + 1]]) if n + 1 < len(dirSectors) else bytes([0,0xFF])
            for i,(kind,track,sector,name,blocks) in enumerate(self.directory[n * 8:n * 8 + 8]):
                e = p + i * 32
                self.image[e+2] = kind
                self.image[e+3],self.image[e+4] = track,sector
                self.image[e+5:e+21] = self._Name(name)
                self.image[e+30],self.image[e+31] = blocks & 0xFF,blocks >> 8
        p = Offset(18,0)                                                        # The BAM and the disk's name
        self.image[p:p+4] = bytes([18,1,0x41,0])
        for t in range(1,TRACKS + 1):
            bits = sum(1 << s for s in self.free[t])
            self.image[p + t * 4:p + t * 4 + 4] = bytes([len(self.free[t]),bits & 0xFF,(bits >> 8) & 0xFF,bits >> 16])
        self.image[p+0x90:p+0xA0] = self._Name(self.name)
        self.image[p+0xA0:p+0xAB] = bytes([0xA0,0xA0]) + self.ident[:2].ljust(2,b"0") + bytes([0xA0,0x32,0x41,0xA0,0xA0,0xA0,0xA0])
        return bytes(self.image)

# *******************************************************************************************
#
#                                           Main
#
# *******************************************************************************************

def Main():
    parser = argparse.ArgumentParser(description = "Convert a T64 tape image to a D64 disk image.")
    parser.add_argument("t64",help = "the tape image")
    parser.add_argument("d64",nargs = "?",help = "the disk image (default : the tape's name, .d64)")
    parser.add_argument("-n","--name",help = "the disk's name (default : the tape's)")
    parser.add_argument("-i","--id",default = "01",help = "the disk's id (default 01)")
    args = parser.parse_args()
    out = args.d64 or os.path.splitext(args.t64)[0] + ".d64"
    try:
        tapeName,files = ReadT64(open(args.t64,"rb").read())
        name = args.name.upper().encode("latin-1") if args.name else tapeName or b"DISK"
        disk = D64(name,args.id.upper().encode("latin-1"))
        for fname,kind,data in files:
            disk.AddFile(fname,kind,data)
        open(out,"wb").write(disk.Build())
    except (TapeError,OSError) as e:
        print("Error : {0}".format(e),file = sys.stderr)
        return 1
    for fname,kind,data in files:
        print("{0:<16} {1:5} bytes, ${2:04X}".format(fname.decode("latin-1"),len(data) - 2,data[0] | (data[1] << 8)))
    print("{0} : {1} file(s)".format(out,len(files)))
    return 0

if __name__ == "__main__":
    sys.exit(Main())
