#!/bin/sh
# build.sh WORK_DIR: WORK_DIR has the parts, sizes.h and replay_keys.h. Makes the program, and a hard disk that starts it.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); cd "$1"
m68k-amigaos-gcc -noixemul -m${CPU:-68020} -O3 -fomit-frame-pointer -Wall -Wno-pointer-sign -I. ${BTF_REPLAY:+-DBTF_REPLAY} ${BTF_PROFILE:+-DBTF_PROFILE} "$HERE/main.c" -s -o Fissure
xdftool() { python3 -c "import os, sys, time; now = float(os.environ.get('SOURCE_DATE_EPOCH', 1.6e9)); time.time = lambda: now
from amitools.tools.xdftool import main; sys.exit(main())" "$@"; } # its clock stopped: the same disk every time
rm -f game.hdf
printf 'Fissure\n' > startup-sequence
xdftool game.hdf create size=8Mi + format Fissure ffs + makedir s + write startup-sequence s/startup-sequence + write Fissure
for i in 0 1 2 3 4 5 6 7 8; do xdftool game.hdf write part$i; done
xdftool game.hdf boot install
xdftool game.hdf list
