# basic.py : writing BASIC on the PC

`source/scripts/basic.py` turns a BASIC program written in a text file, in any editor, into a PRG file the C65 can load and run :

```
basic.py game.txt                  # makes game.prg
basic.py game.txt -o other.prg     # names it
basic.py game.txt --c64            # C64 BASIC (for GO64) : loaded at $0801
```

- **The text** is as it would be typed : a line number, then the statements. Keywords can be in either case, and all of BASIC 10's are known (DLOAD, BANK, BEGIN, and the rest). Lines can be in any order; blank lines, and lines starting with `#` or `;`, are skipped.
- **Letters** : lower case is shown as capitals on the C65 (its normal upper case mode), and capitals as the shifted graphics, as typing them would. A file typed all in capitals, as listings often are, is all unshifted.
- **Codes** : in quotes, names in braces are control codes, as in printed listings : `{clr}`, `{home}`, `{up}` `{down}` `{left}` `{right}`, `{rvs on}` `{rvs off}`, `{del}` `{inst}`, `{f1}`-`{f8}`, the colours `{blk}` `{wht}` `{red}` `{cyn}` `{pur}` `{grn}` `{blu}` `{yel}` `{orng}` `{brn}` `{lred}` `{gry1}` `{gry2}` `{lgrn}` `{lblu}` `{gry3}`, or any byte, `{147}` or `{$93}`. `{down*5}` (or `{5 down}`) repeats one.
- **Errors** (no line number, an unknown code, a line too long) give the line of the text file.

To run it, put it on a disk (`control.py d81 put game.prg`), or load it straight into memory : `control.py load game.prg` then `control.py run`, or `make run ARGS="-load game.prg -run"` on the PC. For example :

```
10 print "{clr}{down*2}hello"
20 for i=1 to 3:print i:next
```

## In a Makefile

The demos build their BASIC programs with it : `source/demos/common.mk` has a rule turning `name.bas` into `build/name.prg`. From Python, `basic.Convert(text)` (or `Convert(text, c64 = True)`) gives the PRG file's bytes.

## Not done

- Abbreviations (`?` for PRINT, `dL` and so on) : keywords must be spelt out.
- Lines are not checked : a syntax error shows only when the C65 runs the line.
- Graphics characters can only be given as `{$xx}` codes, or by capitals (shifted letters).

**A ROM bug**, to know when writing programs : in a program, `RUN "NAME"` gives ?BREAK ERROR on a real C65 (typed, it works). The emulator fixes it (`documents/components/rompatch.md`), but for programs that should work anywhere use `DLOAD "NAME"` : in a program it loads the program and runs it from the start. The demo menu does this.

