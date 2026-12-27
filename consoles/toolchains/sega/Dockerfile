# The compilers for the Sega 32X: sh-elf (C, C++) for its two SH-2s and m68k-elf (C) for the Mega Drive's 68000.
# Built from the GNU sources, which are checked against the digests below.
FROM debian:bookworm-slim@sha256:8fc23199a66929a35c183c2592c022cd5a99f07fd512fc0e1b9cee4b7329fe2c AS build
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl g++ make xz-utils texinfo libgmp-dev libmpfr-dev libmpc-dev zlib1g-dev bison flex file
WORKDIR /b
RUN curl -fsSLO https://ftpmirror.gnu.org/binutils/binutils-2.41.tar.xz && curl -fsSLO https://ftpmirror.gnu.org/gcc/gcc-12.4.0/gcc-12.4.0.tar.xz \
 && curl -fsSLO https://sourceware.org/pub/newlib/newlib-4.3.0.20230120.tar.gz && sha256sum * | tee sums
COPY SHA256SUMS .
RUN sha256sum -c SHA256SUMS && for f in *.tar.*; do tar xf $f; done && ln -s ../newlib-4.3.0.20230120/newlib ../newlib-4.3.0.20230120/libgloss gcc-12.4.0/
# GCC bug 106609 (fixed in 13, never in 12): these two return bool, and being called as int made tests for zero vanish from SH code.
RUN sed -i -E 's/^extern int (t_reg_operand|negt_reg_operand) /extern bool \1 /' gcc-12.4.0/gcc/config/sh/sh_treg_combine.cc \
 && test "$(grep -cE '^extern bool (t|negt)_reg_operand ' gcc-12.4.0/gcc/config/sh/sh_treg_combine.cc)" = 2
RUN set -e; for t in "sh-elf c,c++ --with-multilib-list=m2 --with-cpu=m2 --with-endian=big" "m68k-elf c --with-cpu=m68000 --disable-multilib"; do \
    set -- $t; T=$1; L=$2; shift 2; P=/opt/toolchains/sega/$T; export PATH=$P/bin:$PATH; \
    mkdir -p bu-$T gc-$T; \
    (cd bu-$T && ../binutils-2.41/configure --target=$T --prefix=$P --disable-nls --disable-werror --disable-gdb >/dev/null && make -j8 MAKEINFO=true >/dev/null 2>&1 && make install MAKEINFO=true >/dev/null 2>&1); \
    (cd gc-$T && ../gcc-12.4.0/configure --target=$T --prefix=$P --enable-languages=$L --with-newlib --disable-nls --disable-libssp --disable-shared --disable-threads --disable-libstdcxx "$@" >/dev/null && (make -j8 MAKEINFO=true > log 2>&1 || { tail -40 log; exit 1; }) && make install MAKEINFO=true >/dev/null 2>&1); done
# that bug's example: without the fix there is no test in the result at all
RUN echo 'int f(int i, int j) { if (i < 0) return 1; if (i + j) return 3; return i; }' > t.c \
 && /opt/toolchains/sega/sh-elf/bin/sh-elf-gcc -m2 -mb -O2 -S -o - t.c | grep -w tst

FROM debian:bookworm-slim@sha256:8fc23199a66929a35c183c2592c022cd5a99f07fd512fc0e1b9cee4b7329fe2c
RUN apt-get update && apt-get install -y --no-install-recommends g++ make zlib1g-dev python3 python3-pil libmpc3 && rm -rf /var/lib/apt/lists/*
COPY --from=build /opt/toolchains /opt/toolchains
