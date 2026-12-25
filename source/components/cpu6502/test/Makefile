# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests the 6502 against SingleStepTests', every opcode (downloaded, a fixed version).
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

STEP_VERSION = 2f6980a2d95757486c7bee24355c360e40e2a224
STEP = build/step-$(STEP_VERSION)

test: build/harness
	python3 fetch6502.py $(STEP_VERSION) $(STEP)
	build/harness $(STEP)

build/harness: harness.c ../src/m65_state.c ../include/m65_execute.h ../include/cpu6502.h
	mkdir -p build
	$(CC) -O2 -Wall -Werror -DRUNTIME -I../include -o $@ harness.c ../src/m65_state.c

clean:
	rm -rf build

.PHONY: test clean
