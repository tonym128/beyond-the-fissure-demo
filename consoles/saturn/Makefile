# make -f consoles/saturn/Makefile in the folder that pack.py made, inside the kit's container
include $(YAUL_INSTALL_ROOT)/share/build.pre.mk

SH_PROGRAM:= game
SH_SRCS:= main.c
SH_CFLAGS+= -O2 -I. $(if $(BTF_REPLAY),-DBTF_REPLAY)

IMAGE_DIRECTORY:= cd
IP_VERSION:= V1.000
IP_RELEASE_DATE:= 20261223
IP_AREAS:= JTUBKAEL
IP_PERIPHERALS:= J
IP_TITLE:= BEYOND THE FISSURE
IP_MASTER_STACK_ADDR:= 0x06004000
IP_SLAVE_STACK_ADDR:= 0x06001E00
IP_1ST_READ_ADDR:= 0x06004000
IP_1ST_READ_SIZE:= 0

include $(YAUL_INSTALL_ROOT)/share/build.post.iso-cue.mk
