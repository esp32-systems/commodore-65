# The tests

| | Against | How long | |
| --- | --- | --- | --- |
| `make -C source/components/cpu4510/test test` | xemu's 65CE02 | Seconds | 800,000 random instructions. The first time it downloads xemu |
| `make -C source/components/cpu6502/test test` | Tests for each opcode | Seconds | C64 mode's 6510 : 186,544 of them |
| `source/tests/restart.py` | What is on after it | Seconds | Reset leaves nothing of the last game in RAM |
| `make -C source/components/sid/test test` | Worked out | Seconds | Frequencies, envelopes, the ADSR bug |
| `make -C source/components/cpu65c02/test` | Klaus Dormann's tests | Seconds | A CPU that the C65 doesn't use |
| `make -C source/demos`, then `-load` each | By eye | A minute | The VIC-III, DMA controller and SIDs |

`source/tests` has test applications for the shared parts, for the board and the PC. On 25th December 2026 they were built for the PC, but not run, or built for the board. `testcpu` was taken out, as the debugger is now part of the machine.

C64 mode's VIC-II and CIAs are compared with VICE by `commodore-128`'s `source/tests/timing/timing.py` and `pictures.py`, with this emulator's program : `EMULATOR=<here>/build/c65 python3 timing.py`. The 1541 is compared there, not here.
