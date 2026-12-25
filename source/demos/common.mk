# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      common.mk
#       Purpose :   The rules for one demo : included by each demo's Makefile.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       The demo's Makefile sets NAME (the program's name) and SOURCE (NAME.asm, or NAME.bas
#       for BASIC), then includes this. Assembler is built by 64tass, with ../include on its
#       path (for c65.asm) ; BASIC by basic.py.
#
# *******************************************************************************************
# *******************************************************************************************

DEMOS = $(dir $(lastword $(MAKEFILE_LIST)))
SCRIPTS = $(DEMOS)../scripts
PYTHON = python3
ASM = 64tass -C -a -q --cbm-prg -I $(DEMOS)include
CONTROL = $(PYTHON) $(SCRIPTS)/control.py
PRG = build/$(NAME).prg

all: $(PRG)

build/%.prg: %.asm $(wildcard $(DEMOS)include/*.asm)
	@mkdir -p build
	$(ASM) -o $@ -L build/$*.lst $<

build/%.prg: %.bas $(SCRIPTS)/basic.py
	@mkdir -p build
	$(PYTHON) $(SCRIPTS)/basic.py $< $@

runtime: $(PRG)
	$(CONTROL) -r load $(PRG)
	$(CONTROL) -r type 'run\n'

board: $(PRG)
	$(CONTROL) load $(PRG)
	$(CONTROL) type 'run\n'

clean:
	rm -rf build

.PHONY: all runtime board clean
