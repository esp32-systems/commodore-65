# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests the 65C02 core on the PC with Klaus Dormann's functional tests
#                   (the 6502 one, and the 65C02 extended opcodes), downloaded at a fixed
#                   version, in flat memory and in the X16's memory map, and times them.
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

BUILD = build
TESTS_VERSION = 7954e2dbb49c469ea286070bf46cdd71aeb29e4b
TESTS = $(BUILD)/dormann-$(TESTS_VERSION)
CC = gcc
CFLAGS = -O2 -Wall -I../include

all: $(BUILD)/harness $(TESTS)
	$(BUILD)/harness $(TESTS)/bin_files

$(TESTS):
	mkdir -p $(BUILD)
	git clone -q https://github.com/Klaus2m5/6502_65C02_functional_tests $(TESTS)
	git -C $(TESTS) checkout -q $(TESTS_VERSION)

$(BUILD)/harness: harness.c dormann.c memory_flat.c memory_x16.c ../src/c02_state.c ../include/c02_execute.h ../include/cpu65c02.h x16_memory.h
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ harness.c dormann.c memory_flat.c memory_x16.c ../src/c02_state.c

clean:
	rm -rf $(BUILD)

.PHONY: all clean
