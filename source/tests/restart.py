# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      restart.py
#       Purpose :   Reset is turning it off and on : in C64 mode, nothing of the last game is left.
#       Date :      29th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#   restart.py [program]    A program with CBM80 is put at $8000, which the KERNAL would start.
#

import os,subprocess,sys,tempfile,time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","scripts"))
import control,machine

PORT = 18162
LEFT = bytes([ 0x09,0x80,0x09,0x80,0xC3,0xC2,0xCD,0x38,0x30,0x4C,0x09,0x80 ])   # Its starts, CBM80, and JMP $8009

def Run(link,frames):
    link.Command("RUN","{0:X}".format(frames))
    control.WaitFrames(link,30)

def Counter(link):                                                              # The program counter
    return int(link.Command("REGS").split()[machine.REGISTERS.index("PC") + 1],16)

def Main():
    program = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE,"..","..","build","c65")
    failed = 0
    with tempfile.TemporaryDirectory() as storage:
        p = subprocess.Popen([program,"-headless","-speed","0","-storage",storage,"-control",str(PORT)],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
        try:
            for i in range(100):
                try: link = control.Link("tcp:localhost:" + str(PORT));break
                except Exception: time.sleep(0.05)
            link.Command("PAUSE")
            link.Command("RESET","1");Run(link,250)                                  # C64 mode
            control.WriteMemory(link,0x8000,LEFT)
            link.Command("RESET","1");Run(link,250)
            pc = Counter(link)
            ok = not 0x8000 <= pc < 0x8100
            print("{0:5} RESET : at ${1:04X}".format("ok" if ok else "WRONG",pc))
            failed += not ok
        finally:
            p.kill();p.wait()
    print("{0} wrong".format(failed))
    return 1 if failed else 0

sys.exit(Main())
