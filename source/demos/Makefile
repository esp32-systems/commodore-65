# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Build all the demos, and a disk with them on.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Each demo is in its own directory, with its own Makefile (which uses common.mk) :
#       make there builds just that one, into its build directory.
#
#       make            build them all, and build/default.d81 : start (the menu, in BASIC),
#                       hello, and the demos
#       make runtime    put the disk in the PC's storage (source/runtime/storage)
#       make board      put it on the board's SD card (control.py)
#       make clean
#
# *******************************************************************************************
# *******************************************************************************************

DEMOS = start hello keyboard sound joystick mouse modes sprites multiplex music blitter hammer helloworld
SCRIPTS = ../scripts
PYTHON = python3

PRGS = $(foreach d,$(DEMOS),$(d)/build/$(d).prg)

all: build/default.d81

build/default.d81: FORCE $(SCRIPTS)/makedisk.py
	@for d in $(DEMOS); do $(MAKE) --no-print-directory -C $$d || exit 1; done
	@mkdir -p build
	$(PYTHON) $(SCRIPTS)/makedisk.py $@ "c65 demos" $(PRGS)

runtime: build/default.d81
	cp build/default.d81 ../runtime/storage/default.d81

board: build/default.d81
	$(PYTHON) $(SCRIPTS)/control.py put build/default.d81 default.d81

clean:
	@for d in $(DEMOS); do $(MAKE) --no-print-directory -C $$d clean; done
	rm -rf build

FORCE:

.PHONY: all runtime board clean FORCE
