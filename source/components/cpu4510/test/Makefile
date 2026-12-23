# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Builds and runs the 4510 test harness, which compares the core with
#                   xemu's, and the 6510's, with SingleStepTests' (both downloaded, at fixed
#                   versions).
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

XEMU_VERSION = e2a668f809b6e7ab12d689a82d773ff35a0ea002
STEP_VERSION = 2f6980a2d95757486c7bee24355c360e40e2a224
BUILD = build
STEP = $(BUILD)/step-$(STEP_VERSION)
XEMU = $(BUILD)/xemu-$(XEMU_VERSION)
LIB = ../..

CFLAGS = -O2 -Wall -Wno-unused-variable -Wno-unused-but-set-variable -DRUNTIME \
         -I../include -I$(LIB)/common/include

all: test

$(XEMU):
	mkdir -p $(BUILD)
	git clone -q https://github.com/lgblgblgb/xemu $(XEMU)
	git -C $(XEMU) checkout -q $(XEMU_VERSION)

SOURCES = harness.c ../src/cpu_tables.c ../src/cpu_lines.c ../src/cpu_disassemble.c

$(BUILD)/harness: $(SOURCES) ../include/cpu_execute.h ../include/cpu_module.h | $(XEMU)
	$(CC) $(CFLAGS) -Ixemu_stub -I$(XEMU) -o $@ $(SOURCES) \
		-x c -include xemu_stub/xemu_config.h $(XEMU)/xemu/cpu65.c $(XEMU)/xemu/cpu65_disasm.c

$(BUILD)/harness6510: harness6510.c $(SOURCES) ../include/cpu6510_execute.h ../include/cpu_module.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ harness6510.c ../src/cpu_tables.c ../src/cpu_lines.c

$(BUILD):
	mkdir -p $(BUILD)

test: test4510 test6510

test4510: $(BUILD)/harness
	$(BUILD)/harness

test6510: $(BUILD)/harness6510
	python3 fetch6510.py $(STEP_VERSION) $(STEP)
	$(BUILD)/harness6510 $(STEP)

clean:
	rm -rf $(BUILD)/harness $(BUILD)/harness6510
