#!/bin/sh
# *******************************************************************************************
#
#       Run c65 on the PC, with source/runtime/storage as its storage (SD card).
#
#       It is run in that directory, so file names are in it, and can have directories in
#       them ; a full path on the PC also works. Options are passed on, e.g.
#
#           run/c65.sh -disk default.d81 -fast
#           run/c65.sh --help
#
#       The emulator itself is build/c65 (make emulator in source/apps/c65, or make
#       emulators at the top) ; it can be run in any directory, which is then its storage,
#       or given one : build/c65 -storage <dir> ...
#
# *******************************************************************************************

ROOT=$(cd "$(dirname "$0")/.." && pwd)
[ -x "$ROOT/build/c65" ] || make -C "$ROOT/source/apps/c65" emulator || exit 1
mkdir -p "$ROOT/source/runtime/storage"
cd "$ROOT/source/runtime/storage" || exit 1
exec "$ROOT/build/c65" "$@"
