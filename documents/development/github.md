# GitHub, and putting it on the board

**The repository isn't on GitHub.** It is https://codeberg.org/paulscottrobson/c65-emulator. `.github/workflows/build.yml` is the C128's, with this project's names, and is ready for when it is. It hasn't been run.

**Before it goes there** : the C65's ROM was in the repository until 25th December 2026, so it is still in its history (`documents/reference/c65-system.rom`). Take it out first. The owner decides.

## A release

**First check that it basically works, on the PC and on the board** (the owner, 25th December 2026), with the commit that is to be released :

1. On the PC, look at the picture each of these leaves. They should both say 42 :

```
build/c65 -c65 -headless -speed 0 -frames 400 -type 'print 6*7\n' -screenshot 1.ppm
build/c65 -c64 -headless -speed 0 -frames 400 -type 'print 6*7\n' -screenshot 2.ppm
```

2. Run the tests in `tests.md`. Only what is in `limits.md` may differ.
3. When GitHub has built it, `python3 source/scripts/flash.py` puts its file on the board, if the owner says that the board can be used. Then the same two, with `control.py` : `reset`, `type`, `shot`, and `cores` for the speed, which should be 50 frames a second.

If all that is right :

```
git tag v1.0
git push origin v1.0
```

That builds them again, and makes a release with all three, the documents and the licence.

**Then test the release's own files**, as they were built again : download all three from it, run the Linux and Windows programs, and put its `.bin` on the board. Write in the release what was checked.

## The board

| | |
| --- | --- |
| `python3 source/scripts/flash.py` | Fetch GitHub's latest, and put it on the board. It needs `gh`, signed in |
| `python3 source/scripts/flash.py c65-board.bin` | A file |
| `esptool write-flash 0 c65-board.bin` | The same, with nothing from here : `../install.md` has it for users |
| `make upload`, in `source/c65` | Build it here, and send it. Quickest when changing the code |

The SD card isn't touched. Anything in the flash's `nvs` part is cleared, but nothing is kept there.

## The Windows version, here

`make windows`, in `source/c65`, makes `build/windows/c65.exe`. It needs `gcc-mingw-w64-x86-64`. Wine runs it.
