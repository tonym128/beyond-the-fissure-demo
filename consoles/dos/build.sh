# In the container: build.sh DIR, which has the data and replay_keys.h. BTF_REPLAY=1 for the recorded run, BTF_RAM=1 for the program for CGA, and BTF_TEXT=1 with it for the one in text.
set -e; cd "$(dirname "$0")"; D=$1; N=FISSURE; [ -z "$BTF_RAM" ] || N=FISSCGA; [ -z "$BTF_TEXT" ] || N=FISSTEXT
wasm -q -ms -2 -fo=$D/draw.obj draw.asm
[ -z "$BTF_RAM" ] || wasm -q -ms -2 -fo=$D/ram.obj ram.asm
wcc -q -ms -2 -ox -s -w4 -zq ${BTF_REPLAY:+-dBTF_REPLAY} ${BTF_RAM:+-dRAM} ${BTF_TEXT:+-dTEXT} -i=$D -fr=$D/main.err -fo=$D/main.obj main.c
wlink option quiet system dos option map=$D/fissure.map option stack=4096 name $D/$N.EXE file $D/main.obj,$D/draw.obj${BTF_RAM:+,$D/ram.obj}
ls -l $D/$N.EXE
