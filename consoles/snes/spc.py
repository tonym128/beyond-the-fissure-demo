"""The sound processor's program, and the few of its instructions it takes, put into bytes."""
import re

OPS = {"mov a,#i": 0xE8, "mov x,#i": 0xCD, "mov y,#i": 0x8D, "mov a,d": 0xE4, "mov x,d": 0xF8, "mov d,a": 0xC4, "mov d,x": 0xD8, "mov d,#i": 0x8F, "mov d,d": 0xFA,
       "mov sp,x": 0xBD, "mov w+y,a": 0xD6, "mov w,a": 0xC5, "eor a,d": 0x44, "cmp x,d": 0x3E, "cmp y,d": 0x7E, "cmp a,#i": 0x68, "inc x": 0x3D, "inc y": 0xFC, "dec x": 0x1D,
       "clrc": 0x60, "adc a,#i": 0x88, "beq r": 0xF0, "bne r": 0xD0, "bra r": 0x2F}

# Ports: F4 is the number of the order, and goes back when it is done. F5 is 0: write F7 to the sound chip's register F6.
# Otherwise F5 bytes follow for address F6/F7, three with each number. F5 back: a bit for each voice changes when it has begun its other half.
PROGRAM = """
        mov x,#$EF
        mov sp,x
        mov a,#0
        mov $01,a
        mov $F5,a
hello:  mov a,$F4
        bne hello
        mov $F4,a
        mov x,#0
main:   mov $F2,#$7C
        mov a,$F3
        beq look
        mov $F3,a
        eor a,$01
        mov $01,a
        mov $F5,a
look:   cmp x,$F4
        beq main
        mov x,$F4
        mov a,$F5
        bne load
        mov $F2,$F6
        mov $F3,$F7
        mov $F4,x
        bra main
load:   mov $02,a
        mov a,$F6
        mov one+1,a
        clrc
        adc a,#1
        mov two+1,a
        adc a,#1
        mov three+1,a
        mov a,$F7
        mov one+2,a
        mov two+2,a
        mov three+2,a
        mov y,#0
        mov $F4,x
        inc x
next:   cmp x,$F4
        bne next
        mov a,$F5
one:    mov $1234+y,a
        mov a,$F6
two:    mov $1234+y,a
        mov a,$F7
three:  mov $1234+y,a
        mov $F4,x
        inc x
        inc y
        inc y
        inc y
        cmp y,$02
        bne next
        dec x
        bra main
"""


def assemble(text, org):
    """Every address loaded to starts at a multiple of 4 from a page's start, so that +1 and +2 never carry."""
    lines, labels, at = [], {}, org
    for l in text.strip("\n").split("\n"):
        m = re.match(r"(?:(\w+):)?\s*(\w+)\s*(.*)", l)
        if m[1]: labels[m[1]] = at
        args, kind, vals = [a.strip() for a in m[3].split(",")] if m[3] else [], [], []
        for a in args:
            v = a.lstrip("#").replace("+y", "")
            if m[2] in ("beq", "bne", "bra"): kind.append("r"); vals.append(("r", v)); continue
            if a in ("a", "x", "y", "sp"): kind.append(a); continue
            if a[0] == "#": kind.append("i"); vals.append(("i", v)); kind[-1] = "#i"; continue
            wide = not re.fullmatch(r"\$[0-9A-F]{2}", v)
            kind.append(("w" if wide else "d") + ("+y" if a.endswith("+y") else "")); vals.append(("w" if wide else "d", v))
        key = (m[2] + " " + ",".join(kind)).strip()
        lines.append((OPS[key], vals)); at += 1 + sum(2 if k == "w" else 1 for k, _ in vals)
    out = bytearray(); num = lambda v: sum(int(p[1:], 16) if p[0] == "$" else int(p) if p.isdigit() else labels[p] for p in v.split("+"))
    for op, vals in lines:
        out.append(op); end = org + len(out) + sum(2 if k == "w" else 1 for k, _ in vals)
        for k, v in reversed(vals): # the source comes first
            n = num(v)
            if k == "w": out += n.to_bytes(2, "little")
            elif k == "r": assert -128 <= n - end <= 127; out.append(n - end & 255)
            else: out.append(n & 255)
    return bytes(out)
