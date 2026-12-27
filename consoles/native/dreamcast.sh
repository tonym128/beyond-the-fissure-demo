# game.elf into a disc image that starts by itself; runs in the container. usage: dreamcast.sh FOLDER VERSION
set -e
. /opt/toolchains/dc/kos/environ.sh
U=$KOS_BASE/utils
cd "$1"; rm -rf disc; mkdir disc
$KOS_CC_BASE/bin/sh-elf-objcopy -R .stack -O binary game.elf game.bin
$U/scramble/scramble game.bin disc/1ST_READ.BIN
$U/makeip/makeip -f -g "BEYOND THE FISSURE" -c "TONY MAMACOS" -d 20261223 -e "V$(echo "$2" | sed -E "s#^([0-9]+)[.]([0-9]+)[.]([0-9]+).*#\1.\2\30#")" IP.BIN
touch -d @$SOURCE_DATE_EPOCH disc/1ST_READ.BIN disc
mkisofs -quiet -C 0,11702 -V FISSURE -G IP.BIN -l -o game.iso disc
# mkisofs writes the time of day into the volume: ours instead
python3 -I - <<'P'
import datetime, os, re
t = datetime.datetime.fromtimestamp(int(os.environ["SOURCE_DATE_EPOCH"]), datetime.timezone.utc)
d = bytearray(open("game.iso", "rb").read())
stamp = t.strftime("%Y%m%d%H%M%S00").encode()
v = 16 * 2048
assert d[v:v + 6] == b"\1CD001"
for at in (813, 830): d[v + at:v + at + 17] = stamp + b"\0"
d[v + 864:v + 881] = stamp + b"\0"
short = bytes((t.year - 1900, t.month, t.day, t.hour, t.minute, t.second, 0))
d[v + 156 + 18:v + 156 + 25] = short
root = int.from_bytes(d[v + 158:v + 162], "little") - 11702
p = root * 2048
while d[p]: d[p + 18:p + 25] = short; p += d[p]
open("game.iso", "wb").write(d)
P
rm -f game.cdi
$U/img4dc/build/cdi4dc/cdi4dc game.iso game.cdi
