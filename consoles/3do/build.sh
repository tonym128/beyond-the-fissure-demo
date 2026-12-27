#!/bin/bash
# In the container: build.sh KIT BUILD_FOLDER
set -e
KIT=$1; ENGINE=$PWD/consoles/3do; cd $2
source $KIT/activate-env >/dev/null
rm -rf disc/System disc/LaunchMe
cp -r $KIT/takeme/System $KIT/takeme/rom_tags $KIT/takeme/signatures disc/
printf 'killkprintf\nmaxmem\n' > disc/AppStartup
3it to-banner -o disc/BannerScreen $ENGINE/banner.png
[ -z "$BTF_REPLAY" ] || EXTRA=-DBTF_REPLAY
armcpp -I$KIT/include/3do -I$KIT/include/community -I. $EXTRA -DNDEBUG=1 -O2 -Otime -zpno_check_stack -bigend -za1 -zi4 -fpu none -arch 3 \
    -apcs 3/32/nofp/swst/wide/softfp -c $ENGINE/main.cpp -o main.o
L=$KIT/lib/3do
armlink -o disc/LaunchMe -match 0x1 -nodebug -noscanlib -nozeropad -remove -aif -reloc -dupok -ro-base 0 $L/cstartup.o \
    $L/{audio,cpluslib,filesystem,graphics,input,intmath,lib3do,music,operamath,string,swi}.lib $KIT/lib/community/{cpplib,svc_funcs,svc_mem,libc}.lib main.o
modbin --name=BeyondTheFissure --stack=16384 disc/LaunchMe disc/LaunchMe
3dt pack disc -o game.iso
