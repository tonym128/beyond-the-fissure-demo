// brr: signed 16-bit samples from stdin to the console's compressed blocks of 16 on stdout. "brr N": block N starts afresh too.
#include <stdio.h>
#include <stdlib.h>
static int clamp(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
int main(int argc, char **argv) {
    const long fresh = argc > 1 ? atol(argv[1]) : -1;
    short in[16]; int p1 = 0, p2 = 0;
    for (long n = 0; fread(in, 2, 16, stdin) == 16; ++n) {
        long long best = -1; unsigned char out[9]; int b1 = 0, b2 = 0;
        for (int f = 0; f < (n && n != fresh ? 4 : 1); ++f) for (int s = 0; s <= 12; ++s) {
            int a = p1, b = p2; long long err = 0; unsigned char o[9] = {(unsigned char)(s << 4 | f << 2)};
            for (int i = 0; i < 16; ++i) {
                int g = 0; // as the chip works it out, on 15 bits
                if (f == 1) g = a + (-a >> 4);
                else if (f == 2) g = 2 * a + (-3 * a >> 5) - b + (b >> 4);
                else if (f == 3) g = 2 * a + (-13 * a >> 6) - b + (3 * b >> 4);
                const int want = (in[i] >> 1) - g, step = 1 << s;
                int d = want * 2 >= 0 ? (want * 2 + step / 2) / step : -((-want * 2 + step / 2) / step);
                if (d > 7) d = 7;
                if (d < -8) d = -8;
                int v = clamp(((d * step) >> 1) + g);
                v = (short)(v * 2) >> 1;
                const long long e = (in[i] >> 1) - v; err += e * e;
                o[1 + i / 2] |= (d & 15) << (i & 1 ? 0 : 4);
                b = a; a = v;
            }
            if (best < 0 || err < best) { best = err; b1 = a; b2 = b; for (int i = 0; i < 9; ++i) out[i] = o[i]; }
        }
        p1 = b1; p2 = b2; fwrite(out, 1, 9, stdout);
    }
    return 0;
}
