# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Hello World, using the Kernal : a base for your own programs.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       This one stands alone (the other demos share ../common.mk), so this directory can
#       be copied and used as the start of a new program. To do that :
#
#           1.  Copy the directory, and rename helloworld.asm to your program's name.
#           2.  Change NAME below to the same name.
#           3.  If the copy is not in source/demos, change SCRIPTS to where control.py is
#               (source/environment/scripts), so that make runtime and make board work.
#
#       make            build build/helloworld.prg
#       make runtime    build it, load it into the PC emulator and run it. The emulator
#                       must be running with -control (in source/apps/c65 :
#                       make run ARGS=-control).
#       make board      the same, on the board, over its USB-C cable.
#       make clean      remove build.
#
#       Building it needs nothing but 64tass (the assembler) and make : the two files here
#       are all there is. Only make runtime and make board need more : Python 3, and
#       control.py (SCRIPTS, below).
#
# *******************************************************************************************
# *******************************************************************************************

#
#       The program's name : the source is NAME.asm, the program build/NAME.prg. On a disk,
#       this is the name it is loaded by (DLOAD "HELLOWORLD").
#
NAME = helloworld

#
#       Where control.py is : the script that talks to the emulator. Only make runtime and
#       make board use it. (It can be given instead : make runtime SCRIPTS=/path/to/scripts)
#
SCRIPTS = ../../environment/scripts

#
#       The assembler, and how it is used :
#
#           -C          labels are case sensitive
#           -a          text is turned into PETSCII, the C65's character codes
#           -q          quiet : only errors
#           --cbm-prg   the output is a PRG file : its load address ($2001), then the code
#
ASM = 64tass -C -a -q --cbm-prg

PYTHON = python3
CONTROL = $(PYTHON) $(SCRIPTS)/control.py

PRG = build/$(NAME).prg

#
#       The default : just build it.
#
all: $(PRG)

#
#       Assemble : the program, and a listing (build/NAME.lst) showing the code made from
#       each line, with its address : useful with the debugger.
#
$(PRG): $(NAME).asm
	@mkdir -p build
	$(ASM) -o $@ -L build/$(NAME).lst $<

#
#       Load it into the PC emulator, straight into memory (as DLOAD would), and type RUN.
#       -r : the runtime's TCP port, rather than the board.
#
runtime: $(PRG) control
	$(CONTROL) -r load $(PRG)
	$(CONTROL) -r run

#
#       The same, on the board.
#
board: $(PRG) control
	$(CONTROL) load $(PRG)
	$(CONTROL) run

clean:
	rm -rf build

#
#       Check control.py is there, before trying to use it.
#
control:
	@test -f $(SCRIPTS)/control.py || { echo "control.py isn't in $(SCRIPTS) : set SCRIPTS (see the top of this file)"; exit 1; }

#
#       These are names of things to do, not files.
#
.PHONY: all runtime board clean control
