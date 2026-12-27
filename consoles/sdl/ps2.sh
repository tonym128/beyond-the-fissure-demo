# The game for the PlayStation 2; the container has no cmake. usage: ps2.sh FOLDER REPLAY(ON or OFF)
set -e
cd "$1"; mkdir -p out; T=tree; P=$PS2SDK/ports
F="-std=gnu++11 -O2 -G0 -D_EE -D__PS2__ -DBTF_EMBED_DATA -Wall -ffile-prefix-map=$1=. -ffile-prefix-map=/src=. -I. -I$T/include -I$T/src -I$P/include -I$P/include/SDL2 -I$PS2SDK/ee/include -I$PS2SDK/common/include -I$PS2DEV/gsKit/include"
[ "$2" = ON ] && F="$F -DBTF_REPLAY"
CXX=mips64r5900el-ps2-elf-g++
for f in /src/consoles/sdl/main_console.cpp data.cpp $T/src/engine/video.cpp $T/src/engine/resource.cpp $T/src/engine/vm.cpp $T/src/engine/sound.cpp $T/src/engine/game_data_rom.cpp $T/src/hal/display.cpp $T/src/hal/storage.cpp; do
  $CXX $F -c $f -o out/$(basename $f .cpp).o &
done
wait
$CXX -T$PS2SDK/ee/startup/linkfile -O2 out/*.o -o out/unpacked.elf -L$PS2SDK/ee/lib -L$P/lib -L$PS2DEV/gsKit/lib -Wl,-zmax-page-size=128 \
  -lSDL2main -lSDL2 -lpatches -lgskit -ldmakit -lps2_drivers -lm
mips64r5900el-ps2-elf-strip out/unpacked.elf
ps2-packer out/unpacked.elf out/game.elf
