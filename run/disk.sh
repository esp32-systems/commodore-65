#!/bin/sh
# *******************************************************************************************
#
#       An example : run the C65 with a disk image from the storage (source/runtime/storage)
#       in drive 0, and type DIR so its directory is shown. The name can be in a directory on
#       the storage, or a full path on the PC. Options after it are passed on.
#
#           run/disk.sh default.d81
#           run/disk.sh games/mydisk.d81 -speed 0
#
# *******************************************************************************************

[ -n "$1" ] || { echo "Usage : $0 <image.d81> [options]";exit 1; }
DISK="$1";shift
exec "$(dirname "$0")/c65.sh" -8 "$DISK" -type 'dir\n' "$@"
