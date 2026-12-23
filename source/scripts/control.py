#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the C65 emulator (on the board, or the runtime) from the PC.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It talks to the control part (components/control) over the board's USB-C port, or the
#       runtime's TCP port (make run ARGS=-control). The board's log is off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted ; so can
#       files in a D81 disk image on it, which this script reads and writes itself, a sector
#       at a time. Disks can be made, put in a drive and taken out. Text can be typed, the
#       screen read, the CPU's registers and memory read and changed, and programs loaded.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,socket,sys,time

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                               The link to the board or runtime
#
# *******************************************************************************************

class Link:
    def __init__(self,port,verbose = False):
        self.verbose = verbose
        self.buffer = b""
        if port.startswith("tcp:"):
            host,number = port[4:].rsplit(":",1)
            try:
                self.socket = socket.create_connection((host,int(number)),timeout = 5)
            except OSError as e:
                raise ControlError("Can't connect to {0} : is the runtime running with -control ? ({1})".format(port,e))
            self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            self.serial = None
        else:
            try:
                import serial
            except ImportError:
                raise ControlError("pyserial is needed for the board : pip install pyserial")
            try:
                self.serial = serial.Serial(port,115200,timeout = 0.1)
            except serial.SerialException as e:
                raise ControlError("Can't open {0} ({1})".format(port,e))
            self.socket = None
        self._Start()

    def _Send(self,data):
        if self.socket is not None:
            self.socket.sendall(data)
        else:
            self.serial.write(data)

    def _Receive(self):
        if self.socket is not None:
            self.socket.settimeout(0.1)
            try:
                data = self.socket.recv(65536)
                if data == b"":
                    raise ControlError("The connection was closed")
                return data
            except socket.timeout:
                return b""
        return self.serial.read(max(1,self.serial.in_waiting))

    def _ReadLine(self,timeout):
        end = time.time() + timeout
        while b"\n" not in self.buffer:
            if time.time() > end:
                raise ControlError("No reply")
            self.buffer += self._Receive()
        line,self.buffer = self.buffer.split(b"\n",1)
        return line.decode("latin-1").strip()

    #
    #       Start : HELLO, until it is answered, skipping any log text before it.
    #
    def _Start(self):
        for attempt in range(5):
            self._Send(b"\nHELLO\n")
            end = time.time() + 2
            while time.time() < end:
                try:
                    line = self._ReadLine(end - time.time())
                except ControlError:
                    break
                if line.startswith("OK C65CONTROL"):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    return
        raise ControlError("The C65 does not answer : is the emulator running ?")

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        if self.verbose:
            print("<",reply[:100],file = sys.stderr)
        if reply.startswith("ERR"):
            raise ControlError("{0} : {1}".format(words[0],reply[4:]))
        if not reply.startswith("OK"):
            raise ControlError("{0} : strange reply {1}".format(words[0],reply[:40]))
        return reply[3:]

    def Close(self):
        try:
            self.Command("BYE",timeout = 2)
        except Exception:
            pass
        if self.socket is not None:
            self.socket.close()
        else:
            self.serial.close()

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):
    return Hex(name.encode("latin-1"))

# *******************************************************************************************
#
#                                   Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        reply = self.link.Command("DIR",Name(directory) or "2F")
        entries = []
        for item in reply.split(",") if reply != "" else []:
            kind,size,name = item.split(":",2)
            name = bytes.fromhex(name).decode("latin-1")
            if name not in (".",".."):
                entries.append((name,kind == "D",int(size,16)))
        return sorted(entries,key = lambda e: (not e[1],e[0].lower()))

    def Read(self,name,offset,count):
        return bytes.fromhex(self.link.Command("READ",Name(name),"{0:X}".format(offset),"{0:X}".format(count)))

    def ReadAll(self,name,progress = None):
        data = b""
        while True:
            part = self.Read(name,len(data),CHUNK)
            data += part
            if progress:
                progress(len(data))
            if len(part) < CHUNK:
                return data

    def Write(self,name,offset,data):
        self.link.Command("WRITE",Name(name),"{0:X}".format(offset),Hex(data))

    def WriteAll(self,name,data,progress = None):
        self.link.Command("CREATE",Name(name))
        for offset in range(0,len(data),CHUNK):
            self.Write(name,offset,data[offset:offset+CHUNK])
            if progress:
                progress(offset + len(data[offset:offset+CHUNK]))

    def Delete(self,name):
        self.link.Command("DELETE",Name(name))

    def Rename(self,old,new):
        self.link.Command("RENAME",Name(old),Name(new))

    def MakeDirectory(self,name):
        self.link.Command("MKDIR",Name(name))

    def Exists(self,name):
        directory,_,leaf = name.rstrip("/").rpartition("/")
        return any(e[0] == leaf for e in self.List(directory or "/"))

# *******************************************************************************************
#
#                       A D81 disk image, read and written a sector at a time
#
# *******************************************************************************************

D81_SIZE = 819200
DIR_TRACK = 40

def ToPetscii(name):
    out = bytearray()
    for c in name.upper()[:16]:
        out.append(ord(c) if 0x20 <= ord(c) < 0x60 else ord("?"))
    return bytes(out)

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

FILE_TYPES = { 0:"DEL",1:"SEQ",2:"PRG",3:"USR",4:"REL",5:"CBM",6:"DIR" }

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

# *******************************************************************************************
#
#                                           Typing
#
# *******************************************************************************************

SPECIAL_KEYS = {
    "return":0x0D,"stop":0x03,"home":0x13,"clr":0x93,"del":0x14,"inst":0x94,
    "down":0x11,"up":0x91,"right":0x1D,"left":0x9D,
    "f1":0x85,"f2":0x89,"f3":0x86,"f4":0x8A,"f5":0x87,"f6":0x8B,"f7":0x88,"f8":0x8C,
    "esc":0x1B,"tab":0x09,"help":0x1F
}
TYPEABLE = "abcdefghijklmnopqrstuvwxyz0123456789 \":;,.=+-*/()!$<>?#%&'@[]^"

def TypeBytes(text):
    out = bytearray()
    for part in re.split(r"(\{[a-z0-9]+\})",text.replace("\\n","\n")):
        if part.startswith("{") and part.endswith("}") and part[1:-1].lower() in SPECIAL_KEYS:
            out.append(SPECIAL_KEYS[part[1:-1].lower()])
            continue
        for c in part:
            if c == "\n":
                out.append(0x0D)
            elif c.lower() in TYPEABLE:
                out.append(ord(c.lower()))
            else:
                raise ControlError("Can't type {0!r}".format(c))
    return bytes(out)

def ScreenText(reply):
    columns,rows,data = reply.split(" ")
    columns,rows = int(columns,16),int(rows,16)
    codes = bytes.fromhex(data)
    lines = []
    for r in range(rows):
        line = ""
        for c in codes[r*columns:(r+1)*columns]:
            c &= 0x7F                                                           # (Not reversed.)
            if c == 0:
                line += "@"
            elif c <= 26:
                line += chr(c + 64)
            elif c < 32:
                line += "[\\]^_"[c - 27]
            elif c < 64:
                line += chr(c)
            else:
                line += "."
        lines.append(line.rstrip())
    return lines

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

UNITS = 4                                                                       # Drives 0-3 : units 8-11

class Controller:
    def __init__(self,link):
        self.link = link
        self.storage = Storage(link)

    def Where(self,drive):                                                      # Image or directory (ending /)
        reply = self.link.Command("DISK",drive)
        return bytes.fromhex(reply).decode("latin-1") if reply != "" else "/"

    def Disk(self,drive):                                                       # Image in a drive, or None
        where = self.Where(drive)
        return None if where.endswith("/") else where.lstrip("/")

    def OpenD81(self,image):
        if image is None:
            image = self.Disk(0)
            if image is None or not image.lower().endswith(".d81"):
                raise ControlError("No D81 is in drive 0 : name the image")
        return D81(self.storage,image)

    def Changed(self,image):                                                    # The C65 must see the change :
        for drive in range(UNITS):                                              # take the disk out and put it back.
            if self.Disk(drive) == image.lstrip("/"):
                self.link.Command("UNMOUNT",drive)
                time.sleep(0.1)
                self.link.Command("MOUNT",drive,Name(image))

    def Type(self,text,wait = False,timeout = 30):
        data = TypeBytes(text)
        for start in range(0,len(data),200):
            self.link.Command("TYPE",Hex(data[start:start+200]))
            self.WaitTyping(timeout)
        if wait:
            self.WaitReady(timeout)

    def WaitTyping(self,timeout = 30):
        end = time.time() + timeout
        while self.link.Command("STATUS").split()[1] == "1":
            if time.time() > end:
                raise ControlError("Typing took too long")
            time.sleep(0.05)

    def WaitReady(self,timeout = 30):                                           # Until READY. is the last line
        end = time.time() + timeout
        last = None
        while time.time() < end:
            time.sleep(0.2)
            try:
                lines = [l for l in ScreenText(self.link.Command("SCREEN")) if l != ""]
            except ControlError:
                continue
            if lines and lines[-1] == "READY." and lines == last:
                return
            last = lines
        raise ControlError("READY. did not come")

def Number(text):
    text = text.strip().lower()
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

def Main():
    parser = argparse.ArgumentParser(description = "Control the C65 emulator, on the board or in the runtime.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> [file]            copy a file to the storage
  rm <file>                     delete a file, or an empty directory
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory

  d81 ls [image]                list a disk image (default : the one in drive 0)
  d81 get [image] <name> [local]   copy a file from a disk (.prg is added)
  d81 put [image] <local> [name]   copy a file to a disk (a PRG)
  d81 rm [image] <name>         delete a file on a disk
  d81 mv [image] <old> <new>    rename a file on a disk

  newdisk <image> [name] [id]   make a new, empty, D81 disk image
  deldisk <image>               delete a disk image (taking it out of a drive)
  mount [drive] <image|dir/>    drive 0-3 is unit 8-11 (default 0) : a D64, D71 or D81
                                image, or a directory (its files, as an SD2IEC)
  umount [drive]                the drive uses the top directory
  disks                         show what each drive (unit) is using

  type <text>                   type text : {return} {stop} {home} {clr} {del} {inst}
                                {up} {down} {left} {right} {f1}-{f8} {esc} {tab} {help}
                                are keys, and \\n is RETURN. -w waits for READY.
  screen                        show the text screen
  shot [local]                  the display, as a PPM file (default shot.ppm)
  regs [reg=value ...]          show the CPU's registers, or change them (A X Y Z B SP PC P)
  peek <address> [count]        show memory, as the CPU sees it (-p : physical addresses)
  poke <address> <byte> ...     change memory (-p : physical addresses)
  load <file.prg> [address]     put a program in memory (from the PC), as DLOAD would
  run                           type RUN
  reset                         reset the C65
  pause / resume                stop and start the C65

numbers are hex ($ or 0x may go before them, # for decimal).""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the runtime, at " + RUNTIME_PORT)
    parser.add_argument("-w","--wait",action = "store_true",help = "type : wait for READY.")
    parser.add_argument("-p","--physical",action = "store_true",help = "peek, poke : physical addresses")
    parser.add_argument("-t","--timeout",type = float,default = 30,help = "seconds to wait for READY.")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.print_help()
        return 0
    port = args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT)
    link = Link(port,args.verbose)
    try:
        Run(Controller(link),args.command,args)
    finally:
        link.Close()
    return 0

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Run(c,words,args):
    command,words = words[0].lower(),words[1:]
    storage = c.storage
    if command == "ls":
        Need(words,0,1,"ls [dir]")
        for name,isDirectory,size in storage.List(words[0] if words else "/"):
            print("{0:>10}  {1}".format("<DIR>" if isDirectory else size,name + ("/" if isDirectory else "")))
    elif command == "get":
        Need(words,1,2,"get <file> [local]")
        local = words[1] if len(words) > 1 else os.path.basename(words[0])
        data = storage.ReadAll(words[0])
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,2,"put <local> [file]")
        data = open(words[0],"rb").read()
        name = words[1] if len(words) > 1 else os.path.basename(words[0])
        storage.WriteAll(name,data,Progress(name,len(data)))
        c.Changed(name)
        print("{0} : {1} bytes".format(name,len(data)))
    elif command == "rm":
        Need(words,1,1,"rm <file>")
        for drive in range(UNITS):
            if c.Disk(drive) == words[0].lstrip("/"):
                c.link.Command("UNMOUNT",drive)
        storage.Delete(words[0])
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(words[0],words[1])
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakeDirectory(words[0])
    elif command == "d81":
        D81Command(c,words)
    elif command == "newdisk":
        Need(words,1,3,"newdisk <image> [name] [id]")
        name = words[1] if len(words) > 1 else os.path.splitext(os.path.basename(words[0]))[0]
        ident = words[2] if len(words) > 2 else "00"
        storage.WriteAll(words[0],D81.Blank(name,ident),Progress(words[0],D81_SIZE))
        c.Changed(words[0])
    elif command == "deldisk":
        Need(words,1,1,"deldisk <image>")
        if not words[0].lower().endswith((".d81",".d64",".d71")):
            raise ControlError("{0} is not a disk image".format(words[0]))
        for drive in range(UNITS):
            if c.Disk(drive) == words[0].lstrip("/"):
                c.link.Command("UNMOUNT",drive)
        storage.Delete(words[0])
    elif command == "mount":
        Need(words,1,2,"mount [drive] <image>")
        drive = int(words[0]) if len(words) == 2 else 0
        c.link.Command("MOUNT",drive,Name(words[-1]))
    elif command in ("umount","unmount"):
        Need(words,0,1,"umount [drive]")
        c.link.Command("UNMOUNT",int(words[0]) if words else 0)
    elif command == "disks":
        for drive in range(UNITS):
            print("Drive {0} (unit {1}) : {2}".format(drive,drive + 8,c.Where(drive)))
    elif command == "type":
        Need(words,1,999,"type <text>")
        c.Type(" ".join(words),args.wait,args.timeout)
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        local = words[0] if words else "shot.ppm"
        c.link.Command("SHOT",Name("shot.ppm"))
        data = storage.ReadAll("shot.ppm")
        storage.Delete("shot.ppm")
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "screen":
        for line in ScreenText(c.link.Command("SCREEN")):
            print(line)
    elif command == "regs":
        names = ["A","X","Y","Z","B","SP","PC","P"]
        for setting in words:
            if "=" not in setting:
                raise ControlError("usage : regs [reg=value ...]")
            reg,value = setting.split("=",1)
            if reg.upper() not in names:
                raise ControlError("No register {0}".format(reg))
            c.link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))
        values = c.link.Command("REGS").split()
        p = int(values[7],16)
        flags = "".join(f if p & (0x80 >> i) else "." for i,f in enumerate("NVEBDIZC"))
        print("  ".join("{0}={1}".format(n,v) for n,v in zip(names,values)) + "  " + flags)
    elif command == "peek":
        Need(words,1,2,"peek <address> [count]")
        address = Number(words[0])
        count = Number(words[1]) if len(words) > 1 else 0x40
        data = b""
        while len(data) < count:
            n = min(CHUNK,count - len(data))
            data += bytes.fromhex(c.link.Command("MEMREAD" if args.physical else "PEEK",
                                                 "{0:X}".format(address + len(data)),"{0:X}".format(n)))
        for i in range(0,len(data),16):
            row = data[i:i+16]
            text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
            print("{0:05X}  {1:<48} {2}".format(address + i," ".join("{0:02X}".format(b) for b in row),text))
    elif command == "poke":
        Need(words,2,999,"poke <address> <byte> ...")
        data = bytes(Number(w) & 0xFF for w in words[1:])
        c.link.Command("MEMWRITE" if args.physical else "POKE","{0:X}".format(Number(words[0])),Hex(data))
    elif command == "load":
        Need(words,1,2,"load <file.prg> [address]")
        data = open(words[0],"rb").read()
        if len(words) > 1:
            address = Number(words[1])
        else:
            address,data = data[0] | (data[1] << 8),data[2:]
        for offset in range(0,len(data),CHUNK):
            c.link.Command("MEMWRITE","{0:X}".format(address + offset),Hex(data[offset:offset+CHUNK]))
        end = address + len(data)
        if address == 0x2001:                                                   # BASIC : where it ends.
            c.link.Command("MEMWRITE","82",Hex(bytes([end & 0xFF,end >> 8])))
        print("${0:04X}-${1:04X}".format(address,end - 1))
    elif command == "run":
        Need(words,0,0,"run")
        c.Type("run{return}",args.wait,args.timeout)
    elif command == "reset":
        c.link.Command("RESET")
    elif command == "pause":
        c.link.Command("PAUSE")
    elif command == "resume":
        c.link.Command("RESUME")
    else:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))

def D81Command(c,words):
    if not words:
        raise ControlError("usage : d81 ls|get|put|rm|mv ...")
    command,words = words[0].lower(),words[1:]
    image = None
    if words and words[0].lower().endswith(".d81"):                             # An image named, or drive 0's
        image,words = words[0],words[1:]
    disk = c.OpenD81(image)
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
        c.Changed(disk.image)
        print("{0} : {1} blocks".format(name.upper(),max(1,(len(data) + 253) // 254)))
    elif command == "rm":
        Need(words,1,1,"d81 rm [image] <name>")
        disk.DeleteFile(words[0])
        disk.Flush()
        c.Changed(disk.image)
    elif command == "mv":
        Need(words,2,2,"d81 mv [image] <old> <new>")
        disk.RenameFile(words[0],words[1])
        disk.Flush()
        c.Changed(disk.image)
    else:
        raise ControlError("Unknown d81 command {0}".format(command))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except (FileNotFoundError,PermissionError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
