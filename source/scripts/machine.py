#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Commodore 65 in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import os
from control import *

NAME = "the Commodore 65"
GREETING = "C65CONTROL"
ROMS = "commodore-65"
HAS = "turbo sound network profile regs type joy mouse nmi screen"
FRAME_RATE = 985248 / (312 * 63)   # 50.12 frames a second
REGISTERS = ["A","X","Y","Z","B","SP","PC","P"]
JOYSTICK = { "up":1,"down":2,"left":4,"right":8,"fire":16 }
PLAYERS = { "1":"1","2":"2" }
DRIVES = { "8":"8","9":"9","10":"A","11":"B" }
TYPING = (5,0)
MEMORIES = { "bank":("BANK {0}","BPOKE {0}","one of its 64K banks") }

ALIASES.update({ "bank":"peek bank" }) # Old words for them

DIR_TRACK = 40
def FromPetscii(data):
    data = data.rstrip(b"\xA0")
    text = ""
    for b in data:
        if 0x41 <= b <= 0x5A or 0xC1 <= b <= 0xDA:
            text += chr((b & 0x7F) + 0x20)                                      # (Shown lower case on the PC.)
        elif 0x20 <= b < 0x60:
            text += chr(b)
        else:
            text += "?"
    return text

def ToPetscii(name):
    out = bytearray()
    for c in name.upper()[:16]:
        out.append(ord(c) if 0x20 <= ord(c) < 0x60 else ord("?"))
    return bytes(out)

D81_SIZE = 819200
class D81:
    def __init__(self,storage,image):
        self.storage = storage
        self.image = image
        self.cache = {}                                                         # 4K blocks read
        self.dirty = set()                                                      # Sectors changed

    @staticmethod
    def Offset(track,sector):
        if not (1 <= track <= 80 and 0 <= sector < 40):
            raise ControlError("Bad track/sector {0}/{1} in the disk".format(track,sector))
        return ((track - 1) * 40 + sector) * 256

    def ReadSector(self,track,sector):
        offset = D81.Offset(track,sector)
        block = offset // CHUNK
        if block not in self.cache:
            data = self.storage.Read(self.image,block * CHUNK,CHUNK)
            if len(data) != CHUNK:
                raise ControlError("{0} is not a D81 disk image".format(self.image))
            self.cache[block] = bytearray(data)
        start = offset % CHUNK
        return self.cache[block][start:start+256]

    def WriteSector(self,track,sector,data):
        assert len(data) == 256
        self.ReadSector(track,sector)
        offset = D81.Offset(track,sector)
        start = offset % CHUNK
        self.cache[offset // CHUNK][start:start+256] = data
        self.dirty.add(offset // 256)

    def Flush(self):                                                            # Write the changed sectors.
        sectors = sorted(self.dirty)
        while sectors:
            first = sectors.pop(0)
            count = 1
            while (sectors and sectors[0] == first + count                      # (A run stops at the end of its
                    and sectors[0] % (CHUNK // 256) != 0):                      # block : the next is another's.)
                sectors.pop(0)
                count += 1
            offset = first * 256
            block = self.cache[offset // CHUNK]
            start = offset % CHUNK
            self.storage.Write(self.image,offset,bytes(block[start:start+count*256]))
        self.dirty = set()

    @staticmethod
    def Blank(name,ident):                                                      # A new, formatted, image
        disk = bytearray(D81_SIZE)
        header = bytearray(256)
        header[0:3] = bytes([DIR_TRACK,3,0x44])
        header[4:20] = ToPetscii(name).ljust(16,b"\xA0")
        header[20:22] = b"\xA0\xA0"
        header[22:24] = ToPetscii(ident).ljust(2,b"0")[:2]
        header[24:29] = b"\xA0" + b"3D" + b"\xA0\xA0"
        disk[D81.Offset(DIR_TRACK,0):D81.Offset(DIR_TRACK,0)+256] = header
        for side in range(2):
            bam = bytearray(256)
            bam[0:2] = bytes([DIR_TRACK,2]) if side == 0 else bytes([0,0xFF])
            bam[2:4] = b"\x44\xBB"
            bam[4:6] = header[22:24]
            bam[6:8] = b"\xC0\x00"
            for t in range(40):
                track = side * 40 + t + 1
                entry = 0x10 + t * 6
                if track == DIR_TRACK:
                    bam[entry:entry+6] = bytes([36,0xF0,0xFF,0xFF,0xFF,0xFF])
                else:
                    bam[entry:entry+6] = bytes([40,0xFF,0xFF,0xFF,0xFF,0xFF])
            o = D81.Offset(DIR_TRACK,1 + side)
            disk[o:o+256] = bam
        o = D81.Offset(DIR_TRACK,3)
        disk[o:o+2] = b"\x00\xFF"
        return bytes(disk)

    #
    #       The block availability map.
    #
    def _BamEntry(self,track):
        sector = 1 if track <= 40 else 2
        return sector,0x10 + ((track - 1) % 40) * 6

    def IsFree(self,track,sector):
        bs,entry = self._BamEntry(track)
        bam = self.ReadSector(DIR_TRACK,bs)
        return (bam[entry + 1 + sector // 8] & (1 << (sector % 8))) != 0

    def SetFree(self,track,sector,free):
        bs,entry = self._BamEntry(track)
        bam = self.ReadSector(DIR_TRACK,bs)
        bit = 1 << (sector % 8)
        was = (bam[entry + 1 + sector // 8] & bit) != 0
        if was == free:
            return
        if free:
            bam[entry + 1 + sector // 8] |= bit
            bam[entry] += 1
        else:
            bam[entry + 1 + sector // 8] &= ~bit & 0xFF
            bam[entry] -= 1
        self.WriteSector(DIR_TRACK,bs,bam)

    def FreeBlocks(self):
        total = 0
        for track in range(1,81):
            if track != DIR_TRACK:
                bs,entry = self._BamEntry(track)
                total += self.ReadSector(DIR_TRACK,bs)[entry]
        return total

    def Allocate(self,near = None):                                             # A free sector, nearest the directory
        order = []
        for distance in range(1,41):
            for track in (DIR_TRACK - distance,DIR_TRACK + distance):
                if 1 <= track <= 80:
                    order.append(track)
        if near is not None and near in order:                                  # Carry on in the same track
            order.remove(near)
            order.insert(0,near)
        for track in order:
            bs,entry = self._BamEntry(track)
            if self.ReadSector(DIR_TRACK,bs)[entry] == 0:
                continue
            for sector in range(40):
                if self.IsFree(track,sector):
                    self.SetFree(track,sector,False)
                    return track,sector
        raise ControlError("The disk is full")

    #
    #       The directory : (track, sector, offset, entry) for each slot.
    #
    def Slots(self):
        track,sector = DIR_TRACK,3
        seen = set()
        while track != 0 and (track,sector) not in seen:
            seen.add((track,sector))
            data = self.ReadSector(track,sector)
            for i in range(8):
                yield track,sector,i * 32,data[i*32:i*32+32]
            track,sector = data[0],data[1]

    def Files(self):
        files = []
        for track,sector,offset,entry in self.Slots():
            if entry[2] != 0:                                                   # (0 : an empty slot.)
                files.append({ "name":FromPetscii(entry[5:21]),"raw":bytes(entry[5:21]),
                               "type":entry[2],"start":(entry[3],entry[4]),
                               "blocks":entry[30] | (entry[31] << 8),
                               "slot":(track,sector,offset) })
        return files

    def Header(self):
        h = self.ReadSector(DIR_TRACK,0)
        return FromPetscii(h[4:20]),FromPetscii(h[22:24])

    def Find(self,name):
        want = ToPetscii(name)
        for f in self.Files():
            if f["raw"].rstrip(b"\xA0") == want:
                return f
        raise ControlError("{0} is not on the disk".format(name))

    def ReadFile(self,name):
        f = self.Find(name)
        data = b""
        track,sector = f["start"]
        seen = set()
        while track != 0:
            if (track,sector) in seen:
                raise ControlError("{0} : its sectors loop".format(name))
            seen.add((track,sector))
            block = self.ReadSector(track,sector)
            if block[0] == 0:
                data += bytes(block[2:block[1]+1])
            else:
                data += bytes(block[2:])
            track,sector = block[0],block[1]
        return data

    def _Chain(self,start):
        track,sector = start
        seen = set()
        while track != 0 and (track,sector) not in seen:
            seen.add((track,sector))
            yield track,sector
            block = self.ReadSector(track,sector)
            track,sector = block[0],block[1]

    def DeleteFile(self,name):
        f = self.Find(name)
        for track,sector in list(self._Chain(f["start"])):
            self.SetFree(track,sector,True)
        track,sector,offset = f["slot"]
        data = self.ReadSector(track,sector)
        data[offset + 2] = 0
        self.WriteSector(track,sector,data)

    def RenameFile(self,old,new):
        f = self.Find(old)
        try:
            self.Find(new)
            raise ControlError("{0} is already on the disk".format(new))
        except ControlError as e:
            if "already" in str(e):
                raise
        track,sector,offset = f["slot"]
        data = self.ReadSector(track,sector)
        data[offset+5:offset+21] = ToPetscii(new).ljust(16,b"\xA0")
        self.WriteSector(track,sector,data)

    def _FreeSlot(self):
        last = None
        for track,sector,offset,entry in self.Slots():
            if entry[2] == 0:
                return track,sector,offset
            last = (track,sector)
        track,sector = last                                                     # The directory is full : another sector.
        for s in range(3,40):
            if self.IsFree(DIR_TRACK,s):
                self.SetFree(DIR_TRACK,s,False)
                data = self.ReadSector(track,sector)
                data[0],data[1] = DIR_TRACK,s
                self.WriteSector(track,sector,data)
                new = bytearray(256)
                new[1] = 0xFF
                self.WriteSector(DIR_TRACK,s,new)
                return DIR_TRACK,s,0
        raise ControlError("The directory is full")

    def WriteFile(self,name,data,kind = 2):
        try:
            self.DeleteFile(name)                                               # Replace it.
        except ControlError as e:
            if "not on the disk" not in str(e):
                raise
        count = max(1,(len(data) + 253) // 254)
        if count > self.FreeBlocks():
            raise ControlError("The disk is full")
        sectors = []
        near = None
        for i in range(count):
            sectors.append(self.Allocate(near))
            near = sectors[-1][0]
        for i,(track,sector) in enumerate(sectors):
            part = data[i*254:i*254+254]
            block = bytearray(256)
            if i == count - 1:
                block[0],block[1] = 0,len(part) + 1
            else:
                block[0],block[1] = sectors[i+1]
            block[2:2+len(part)] = part
            self.WriteSector(track,sector,block)
        track,sector,offset = self._FreeSlot()
        d = self.ReadSector(track,sector)
        entry = bytearray(d[offset:offset+32])
        entry[2:32] = bytes(30)
        entry[2] = 0x80 | kind
        entry[3],entry[4] = sectors[0]
        entry[5:21] = ToPetscii(name).ljust(16,b"\xA0")
        entry[30],entry[31] = count & 0xFF,count >> 8
        d[offset+2:offset+32] = entry[2:32]
        self.WriteSector(track,sector,d)

FILE_TYPES = { 0:"DEL",1:"SEQ",2:"PRG",3:"USR",4:"REL",5:"CBM",6:"DIR" }
def D81Command(link,storage,words):
    if not words:
        raise ControlError("usage : d81 ls|get|put|rm|mv ...")
    command,words = words[0].lower(),words[1:]
    image = None
    if words and words[0].lower().endswith(".d81"):                             # An image named, or drive 0's
        image,words = words[0],words[1:]
    if image is None:                                                           # Or drive 8's
        image = bytes.fromhex(link.Command("DISK","8")).decode("utf-8")
        if not image.lower().endswith(".d81"): raise ControlError("Drive 8 has no D81 : name one")
    disk = D81(storage,image)
    if command == "ls":
        Need(words,0,0,"d81 ls [image]")
        name,ident = disk.Header()
        print('0 "{0:<16}" {1} 3D'.format(name,ident))
        for f in disk.Files():
            print('{0:<5}"{1}"{2:<{3}} {4}'.format(f["blocks"],f["name"],"",16 - len(f["name"]),
                                                FILE_TYPES.get(f["type"] & 7,"???")))
        print("{0} BLOCKS FREE.".format(disk.FreeBlocks()))
    elif command == "get":
        Need(words,1,2,"d81 get [image] <name> [local]")
        data = disk.ReadFile(words[0])
        local = words[1] if len(words) > 1 else words[0].lower() + ".prg"
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,2,"d81 put [image] <local> [name]")
        data = open(words[0],"rb").read()
        name = words[1] if len(words) > 1 else os.path.splitext(os.path.basename(words[0]))[0]
        disk.WriteFile(name,data)
        disk.Flush()
        print("{0} : {1} blocks".format(name.upper(),max(1,(len(data) + 253) // 254)))
    elif command == "rm":
        Need(words,1,1,"d81 rm [image] <name>")
        disk.DeleteFile(words[0])
        disk.Flush()
    elif command == "mv":
        Need(words,2,2,"d81 mv [image] <old> <new>")
        disk.RenameFile(words[0],words[1])
        disk.Flush()
    else:
        raise ControlError("Unknown d81 command {0}".format(command))

MODES = { "c65":"0","c64":"1" }
#
#       The text on the screen.
#
def ScreenLines(link):
    columns,rows,data = link.Command("SCREEN").split()
    width,height,data = int(columns,16),int(rows,16),bytes.fromhex(data)
    lines = []
    for y in range(height):
        row = [ c & 0x7F for c in data[y * width:(y + 1) * width] ]
        lines.append("".join(chr(c + 0x40) if c < 0x20 else chr(c) if c < 0x40 else chr(c) if 0x41 <= c < 0x5B or 0x61 <= c < 0x7B else "." for c in row).rstrip())
    return lines

def InDrive(link,drive,name = None):                                            # (A drive always has something : a directory, / for none.)
    if name is not None and TakenOut(name): name = "/"
    return Text(link.Command("DISK",drive,*([ Name(name) ] if name is not None else []),timeout = 60))

def ShowRegisters(link,values):                                                 # The first says which CPU it is
    p = int(values[1 + REGISTERS.index("P")],16)
    print(("6510 : " if values[0] == "6" else "4510 : ") +
          "  ".join(n + "=" + v for n,v in zip(REGISTERS,values[1:]) if values[0] != "6" or n not in "ZB") + "  " +
          "".join(c if p & (0x80 >> i) else "." for i,c in enumerate("NVEBDIZC")))

@Command("d81 ls [image]\nd81 get [image] <name> [local]\nd81 put [image] <local> [name]\nd81 rm [image] <name>\nd81 mv [image] <old> <new>",
    "what is on a D81 (drive 8's, if none is named)\ncopy a file from it\ncopy a program to it\ndelete a file on it\nrename one","files",(1,MANY))
def D81Command(link,storage,words,args):
    D81Command(link,storage,words)

@Command("newdisk <image> [name] [id]","make an empty D81","files",words = (1,3))
def NewdiskCommand(link,storage,words,args):
    name = words[1] if len(words) > 1 else os.path.splitext(os.path.basename(words[0]))[0]
    storage.WriteAll(words[0],D81.Blank(name,words[2] if len(words) > 2 else "00"),Progress(words[0],D81_SIZE))

@Command("reset [c65 | c64]","reset, and start in a mode (default c65)",words = (0,1))
def ResetCommand(link,storage,words,args):
    if words and words[0] not in MODES: raise ControlError("reset [c65 | c64]")
    link.Command("RESET",MODES[words[0]] if words else "0")

@Command("io <address> [value]","read a chip's register, or write it","memory",words = (1,2))
def IoCommand(link,storage,words,args):
    print(link.Command("IO",*[ "{0:X}".format(Number(w)) for w in words ]))

@Command("load <local> [address] [go]","put a program from the PC in memory, where its first two bytes say (or as it is, at an address), and start it there",words = (1,2))
def LoadCommand(link,storage,words,args):
    go = len(words) > 1 and words[-1] == "go"
    if go:
        words.pop()
    data = open(words[0],"rb").read()
    if len(words) > 1:
        address = Number(words[1])
    else:
        address,data = data[0] | (data[1] << 8),data[2:]
    WriteMemory(link,address,data,"BPOKE 0")
    end = address + len(data)
    pointer = { 0x2001:0x82,0x0801:0x2D }.get(address)                      # BASIC : where the program ends
    if pointer is not None and not go: WriteMemory(link,pointer,bytes([end & 0xFF,end >> 8]),"BPOKE 0")
    if go:
        link.Command("SETREG","PC","{0:X}".format(address))
    print("${0:04X}-${1:04X}".format(address,address + len(data) - 1))
