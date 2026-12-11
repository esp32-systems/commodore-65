include ../../environment/system.make
APPNAME = c65
CPU_DEBUGGER = 1
#
#       The ROM is built in, as a C array made from documents/c65-system.rom.
#
ROMSOURCE = $(CURDIR)/c65_rom.c
RUNDEPS = $(ROMSOURCE)
include $(BUILDENVDIR)board.make

$(ROMSOURCE): $(ROOTDIR)../documents/c65-system.rom $(BUILDENVDIR)scripts/bin2c.py
	$(PYTHON) $(BUILDENVDIR)scripts/bin2c.py $< $@ c65Rom

prepare: $(ROMSOURCE)
