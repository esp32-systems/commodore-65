# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Copies the C65's ROMs to where they are used, if they are the right ones.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py <vice's data directory> [the C65's ROM, a file]
#
#       They are put in build/roms/commodore-65, with their names, where the PC's emulator looks as well as in
#       /systems/roms/commodore-65 on its storage. "control.py roms" sends them from there to the SD card. Any that
#       aren't there, or aren't right, are listed : the rest are still copied. See documents/roms.md.
#
import hashlib,os,sys

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/commodore-65")
SYSTEM = "911210.bin","3c56839adfe427e55eca079b809d88422b481002c6b11d7b4617c685f3f0828a" # And its SHA-256
DRIVE = "dos1541-325302-01+901229-05.bin","d1d45afb46fd4e2b48d93ca367b889d75654a3b7acf73044e51f6d880c09369e"

if len(sys.argv) < 2: sys.exit("getroms.py <vice's data directory> [the C65's ROM, a file]")
wanted = [(os.path.join(sys.argv[1],"DRIVES",DRIVE[0]),DRIVE)]
if len(sys.argv) > 2: wanted.append((sys.argv[2],SYSTEM))
os.makedirs(TARGET,exist_ok = True)
bad = 0
for path,(name,sha) in wanted:
    try: data = open(path,"rb").read()
    except OSError: data = b""
    if hashlib.sha256(data).hexdigest() != sha:
        print("{0} {1}".format(path,"isn't the right ROM" if data else "isn't there"));bad += 1
        continue
    with open(os.path.join(TARGET,name),"wb") as f: f.write(data)
print("{0} of {1} ROMs, in {2}".format(len(wanted) - bad,len(wanted),TARGET))
sys.exit(1 if bad else 0)
