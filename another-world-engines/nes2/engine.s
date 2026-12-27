; Beyond the Fissure for the NES, second engine: a 6502 at 1.79 MHz, an MMC5 cartridge of 1 MB with 64 KB of memory.
;
; The scripts are programs of the 6502 (script.py), all shapes were drawn when the cartridge was made (cartridge.py). A picture is
; 160x96: 20 columns of 12 tiles. Of every tile there are two: the one that is shown and the one that is made. A page is not drawn
; when the script says so, but written down. When it is to be shown, its list is compared with the last one's, and only the
; tiles where they differ are made again: first what is to be drawn on it is gathered, without what something else covers, then
; the set of colours is chosen that suits it best, then it is drawn. They are sent while the lines below the picture are not
; drawn, and when all are there the tiles change places at once.
.setcpu "6502"
.macpack longbranch

COLS = 20
ROWS = 12
TILES = 240
BIAS = 128                      ; lines are counted from here, so that they are never below 0
LATE = 3                        ; sixtieths
LEAVE = 5                       ; pictures that may be left out in a row
MOST = 127                      ; shapes in a list
STILL = 100

; memory at $6000 and $A000
WORK_RAM = 0
LIST_RAM = 3
PAGE0 = 1
PAGE3 = 2
SPILL = 4                       ; what was drawn when a list overflows

.macro data_bank                ; a at $8000
        sta dbank
        sta $5114
.endmacro
.macro use bank                 ; at $6000
        lda #bank
        sta rbank
        sta $5113
.endmacro

.segment "ZEROPAGE"
at_x:   .res 2                  ; what the script gives
at_y:   .res 2
zoom_now: .res 2
sbank:  .res 1                  ; the script's bank
dbank:  .res 1
rbank:  .res 1
abank:  .res 1                  ; page at $A000 while painting
p:      .res 2
q:      .res 2
m:      .res 2
t0:     .res 1
t1:     .res 1
t2:     .res 1
; a shape
s_bank: .res 1
s_lo:   .res 1
s_hi:   .res 1
s_col:  .res 1
s_ylo:  .res 1
s_yhi:  .res 1
r_n:    .res 1                  ; columns left of its record
; the tile that is made
P0:     .res 8
P1:     .res 8
tile:   .res 1                  ; its number: column * 12 + row
col:    .res 1
row:    .res 1
top:    .res 1                  ; its first line, and the one after its last
bottom: .res 1
set_lo: .res 1                  ; the game's colours in it
set_hi: .res 1
big_lo: .res 1                  ; and those that fill much of it
big_hi: .res 1
cleared: .res 1                 ; since the last picture
nops:   .res 1
stop_:  .res 1
have_0: .res 1
last_task: .res 1               ; the highest there is
bare:   .res 1                  ; page 0 is behind it all
moved:  .res 1                  ; the tile lies in two of one page: 1, the first of them, how far down
moved_at: .res 1
moved_by: .res 1
lit:    .res 1                  ; there is light on it
cover:  .res 1                  ; something fills it all
lutq:   .res 1                  ; the set of colours * 16; 64 while a page is made
v0:     .res 1
v1:     .res 1
hdr:    .res 1
y_:     .res 1
ye:     .res 1
yend:   .res 1
a_:     .res 1
b_:     .res 1
off_:   .res 1
nm:     .res 1
len1:   .res 1
ent:    .res 1
o_:     .res 1
last_lo: .res 1
last_hi: .res 1
last_q: .res 1
last_big: .res 2
bgrow:  .res 1
; pages
draw:   .res 1                  ; the page the script draws on: 0, 1 (the picture), 3
count:  .res 1
held:   .res 1
base:   .res 9                  ; kind, bank or colour, by (2), bank2, by2 (2), versions of both
held_base: .res 9
room_count: .res 1
room_page: .res 1
version: .res 5                 ; by bank
added:  .res 1
whole:  .res 1
nent:   .res 1
lut_now: .res 1
new_colours: .res 1
pal_bank: .res 1
pal_at: .res 2
; the screen
qhead:  .res 1
qtail:  .res 1
qend:   .res 1
f1head: .res 1
f1tail: .res 1
f1end:  .res 1
f2head: .res 1
f2tail: .res 1
f2end:  .res 1
job:    .res 2
jobn:   .res 1
sp_irq: .res 1
c_lo:   .res 1                  ; columns that are made at once
c_hi:   .res 1
src:    .res 1                  ; the list they are made from: 0 the picture's, 1 a room's
lut_next: .res 1                ; its number, bank, address
lut_bank: .res 1
lut_at: .res 2
first_new: .res 1
f1start: .res 1
f2start: .res 1
spills: .res 1
paused: .res 1
run_over: .res 1
kn:     .res 1
mhead:  .res 1                  ; marks: where a picture ends
mtail:  .res 1
clock:  .res 2
due:    .res 2
fifths: .res 1
left_out: .res 1
vb:     .res 1
busy:   .res 1
off_now: .res 1                 ; nothing is drawn now: the vertical interrupt turns it on again
budget: .res 1
shared: .res 1
sp_:    .res 2                  ; the interrupt's own
i0:     .res 1
i1:     .res 1
i2:     .res 1
i3:     .res 1
pad:    .res 1
tapped: .res 1
part_next: .res 1
sp_save: .res 1
cur:    .res 1                  ; the task that runs
nn_lo:  .res 1
nn_hi:  .res 1
rp:     .res 2                  ; the recorded run
rused:  .res 2
shown:  .res 2                  ; pictures, for the tests
part_now: .res 1
ticks:  .res 2

.exportzp at_x, at_y, zoom_now, shown, part_now, ticks, clock, spills, run_over, left_out, count, nent, dbank, sbank

.segment "BSS"
VLO:    .res 256
VHI:    .res 256
task_bank: .res 64
task_lo: .res 64
task_hi: .res 64
off:    .res 64
next_bank: .res 64
next_lo: .res 64
next_hi: .res 64
off_next: .res 64
V0:     .res 80                 ; for each set, and for each of the game's colours in it: the two bits, as whole bytes. The fifth is for pages
V1:     .res 80
LM0:    .res 20                 ; what each of a set's four becomes in the light
LM1:    .res 20
col_dirty: .res 20
chead:  .res 20                 ; the first and last shape of each column
state:  .res 240                ; by tile: 1 to be made; 128: the second one of the two is the one made last

next_palette: .res 1

.segment "WORK"
QT:     .res 16*128             ; tiles to be sent: byte k of tile x is at QT + 128k + x
QHI:    .res 128
QLO:    .res 128
F1:     .res 256                ; places of tiles that change, and what they become: in the upper seven rows
F1A:    .res 256
F2:     .res 256                ; and in the lower five
F2A:    .res 256
Lb:     .res 128
Ll:     .res 128
Lh:     .res 128
Lc:     .res 128
Ly:     .res 128
Lz:     .res 128
Ob:     .res 128
Ol:     .res 128
Oh:     .res 128
Oc:     .res 128
Oy:     .res 128
Oz:     .res 128
Rb:     .res STILL
Rl:     .res STILL
Rh:     .res STILL
Rc:     .res STILL
Ry:     .res STILL
Rz:     .res STILL
mk_q:   .res 4
mk_1:   .res 4
mk_2:   .res 4
mk_dlo: .res 4
mk_dhi: .res 4
mk_pal: .res 4
PALS:   .res 17                 ; what the script has asked for
PALETTES: .res 64               ; what is sent with each mark
; sound
v_bank: .res 4
v_lo:   .res 4
v_hi:   .res 4
v_slo:  .res 4
v_shi:  .res 4
v_vol:  .res 4
v_from: .res 4                  ; the game's clock when it was started
v_from1: .res 4
v_top:  .res 4
v_reg:  .res 4

.segment "LISTS"
W0:     .res 256                ; how bad each half of a set of colours is, in the four sets
W1:     .res 256
W2:     .res 256
W3:     .res 256
X0:     .res 256
X1:     .res 256
X2:     .res 256
X3:     .res 256
En:     .res 256                ; shapes by column: the next one, where its data goes on, the line it is at, the one after its last
Eb:     .res 256
El:     .res 256
Eh:     .res 256
Ey:     .res 256
Ez:     .res 256
Gk:     .res 160                 ; what is drawn on a tile: 0 fills, 1 a mask for each line, 2 the same for all
Gc:     .res 160
Ga:     .res 160
Ge:     .res 160
Gl:     .res 160
Gh:     .res 160
Gb:     .res 160
W:      .res 64
kcol:   .res 4                  ; a page's tile while it is made
kof:    .res 16

; a page's tiles: up to four colours, and masks for the second to the fourth
M1 = $A000
M2 = $A800
M3 = $B000
C0 = $B800
C1 = $B900
C2 = $BA00
C3 = $BB00
SL = $BC00
SH = $BD00
BL = $BE00
BH = $BF00

.exportzp t0
.export put_at, put_all, draw_vv, draw_vi, draw_iv, draw_ii, zoom_var, zoom_is, set_0, set_byte, set_word, set_var, add_1, sub_1, down, add_byte, add_word, sub_byte, add_var, sub_var, and_byte, and_word, or_word, shift_left, shift_right, task_at
.export next_palette, off_next, far_jump, far_call, pause, end, put, move, zoom, tasks, page, fill, copy, show, play, load, next_lo, next_hi, next_bank

.ifndef TUNE
TUNE = 55
.endif

.include "paint.s"
.include "screen.s"
.include "machine.s"
