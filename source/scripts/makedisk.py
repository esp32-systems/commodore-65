#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      makedisk.py
#       Purpose :   Make a D81 disk image from PRG files.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       makedisk.py <image.d81> <disk name> <file.prg> ...
#
#       Each file goes on the disk as a PRG, named as the file without .prg. It uses
#       control.py's D81 code, on an image in memory.
#
# *******************************************************************************************
# *******************************************************************************************

import os,sys
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import control

class MemoryStorage:                                                            # What D81 reads and writes
    def __init__(self,data):
        self.data = bytearray(data)
    def Read(self,name,offset,count):
        return bytes(self.data[offset:offset+count])
    def Write(self,name,offset,data):
        self.data[offset:offset+len(data)] = data

if len(sys.argv) < 3:
    print("makedisk.py <image.d81> <disk name> <file.prg> ...")
    sys.exit(1)
storage = MemoryStorage(control.D81.Blank(sys.argv[2],"01"))
disk = control.D81(storage,sys.argv[1])
for name in sys.argv[3:]:
    disk.WriteFile(os.path.splitext(os.path.basename(name))[0],open(name,"rb").read())
disk.Flush()
open(sys.argv[1],"wb").write(storage.data)
