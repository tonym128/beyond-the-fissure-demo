"""The sound driver for the Mega Drive's Z80: 4 voices of signed 8-bit samples at 8 kHz, mixed 32 ms ahead.

The Z80 has no timer to rely on, so the code itself is the clock: a sample goes out every PERIOD cycles, wherever the
program is. This file puts the instructions into bytes, counts their cycles, and puts the output where it is due.
While `busy` is set the cartridge is not touched, as the Z80 would stand still until a copy to video memory is over;
the sound goes on from what is mixed already.

A program is made of nodes. Each begins with an output and takes a whole number of periods, so any may follow any.
"""
PERIOD = 447 # of 3579545 a second
BLOCK = 64   # samples mixed at a time
VOICES, RING, VOLUMES, STACK = 0x0F00, 0x0E00, 0x1000, 0x0E00 # voices: 16 bytes each. 0: address in the window, 2: bank, 3: blocks left, 5: on, 6: volume's page, 7: start; 8 to 14: what to start with, 13: again and again?
BUSY, WRITE = 0x0F40, 0x0F41
SIZE = 0x2000

I = { # bytes, cycles; n: a byte, w: a word, d: a place in the voice
    "exx": ("D9", 4), "ld a,(bc)": ("0A", 7), "add a,d": ("82", 4), "ld (hl),a": ("77", 7), "inc c": ("0C", 4), "ld a,(w)": ("3A w", 13), "ld (w),a": ("32 w", 13),
    "or a": ("B7", 4), "jp w": ("C3 w", 10), "jp z,w": ("CA w", 10), "jp nz,w": ("C2 w", 10), "jp nc,w": ("D2 w", 10), "jp po,w": ("E2 w", 10), "pop de": ("D1", 12),
    "ld c,e": ("4B", 4), "ld c,d": ("4A", 4), "add a,(hl)": ("86", 7), "ld a,n": ("3E n", 7), "adc a,n": ("CE n", 7), "inc l": ("2C", 4), "ld sp,hl": ("F9", 6), "ld sp,w": ("31 w", 10),
    "ld l,(ix+d)": ("DD 6E d", 19), "ld h,(ix+d)": ("DD 66 d", 19), "ld a,(ix+d)": ("DD 7E d", 19), "ld (ix+d),a": ("DD 77 d", 19), "ld (ix+d),l": ("DD 75 d", 19), "ld (ix+d),h": ("DD 74 d", 19),
    "ld b,(ix+d)": ("DD 46 d", 19), "ld ix,w": ("DD 21 w", 14), "ld de,w": ("11 w", 10), "add ix,de": ("DD 19", 15), "cp n": ("FE n", 7), "ld hl,w": ("21 w", 10), "ld l,a": ("6F", 4), "ld h,n": ("26 n", 7),
    "rrca": ("0F", 4), "xor a": ("AF", 4), "add hl,de": ("19", 11), "ld a,h": ("7C", 4), "or l": ("B5", 4), "dec hl": ("2B", 6), "ld a,c": ("79", 4), "sub (hl)": ("96", 7), "neg": ("ED 44", 8), "add a,n": ("C6 n", 7),
    "ld a,ixl": ("DD 7D", 8), "dec a": ("3D", 4), "jr nz,back3": ("20 FD", 12), "nop": ("00", 4), "or n": ("F6 n", 7), "inc de": ("13", 6), "di": ("F3", 4), "ld bc,w": ("01 w", 10), "ld d,n": ("16 n", 7),
    "ld (hl),n": ("36 n", 10), "inc hl": ("23", 6), "ld a,(hl)": ("7E", 7), "and n": ("E6 n", 7), "djnz back5": ("10 FB", 13), "ld b,n": ("06 n", 7), "jp m,w": ("FA w", 10), "ld a,b": ("78", 4)}


class Code:
    def __init__(self): self.out, self.labels, self.fix, self.t = bytearray(), {}, [], 0
    def label(self, name): assert name not in self.labels; self.labels[name] = len(self.out)
    def put(self, text):
        """"instruction | value": one instruction, and what is in the place of n, w or d."""
        op, _, v = (s.strip() for s in text.partition("|")); b, cycles = I[op]; self.t += cycles
        for x in b.split():
            if x in "nd": self.out.append(int(v, 0) & 255)
            elif x == "w":
                self.fix.append((len(self.out), v)); self.out += b"\0\0"
            else: self.out.append(int(x, 16))
    def cycles(self, atom): return sum(I[a.partition("|")[0].strip()][1] for a in atom)
    def wait(self, n):
        """n cycles, or a few less. A and the flags are lost."""
        if n >= 60:
            k = (n - 20) // 16; self.put(f"ld a,n | {k}"); self.put("dec a"); self.put("jr nz,back3"); self.t += 16 * k - 5 - 16; n -= 16 * k + 2
        best = min((n - 10 * j - 7 * o - 4 * z, j + o + z, z, o, j) for j in range(2) for o in range(7) for z in range(9) if n - 10 * j - 7 * o - 4 * z >= 0)
        for name, k in zip(("nop", "or n | 0"), best[2:4]):
            for _ in range(k): self.put(name)
        if best[4]: self.put(f"jp w | {len(self.out) + 3}")
        return best[0]
    def output(self):
        for a in ("exx", "ld a,(bc)", "add a,d", "ld (hl),a", "inc c", "exx"): self.put(a)

    def node(self, name, atoms, ends):
        """atoms: lists of instructions no output may come between. A jump to another node in them is taken when the period is over. ends: the jump out."""
        self.label(name); self.t = 0; self.output(); due = PERIOD; holds, leaves = [], []
        for atom in atoms:
            hold = atom == ["hold"]
            if hold: atom = [f"ld a,(w) | {BUSY}", "or a", f"jp nz,w | hold_{name}_{len(holds)}"]
            if self.t + self.cycles(atom) + 4 > due: self.wait(due - self.t); self.output(); due += PERIOD
            for a in atom:
                op, _, to = (x.strip() for x in a.partition("|"))
                if op[:2] == "jp" and op != "jp w" and to[:2] not in ("ok", "ho"): self.put(f"{op} | leave_{name}_{len(leaves)}"); leaves.append((self.t, due, to))
                else: self.put(a)
            if hold: self.label(f"back_{name}_{len(holds)}"); holds.append((self.t, due))
        tail = self.cycles(ends)
        if self.t + tail > due: self.wait(due - self.t); self.output(); due += PERIOD
        self.wait(due - self.t - tail)
        for e in ends: self.put(e)
        periods = due // PERIOD
        for i, (t, due, to) in enumerate(leaves): self.label(f"leave_{name}_{i}"); self.t = t; self.wait(due - t - 10); self.put(f"jp w | {to}")
        for i, (t, due) in enumerate(holds): # from here to the same place in the next period
            self.label(f"hold_{name}_{i}"); self.t = t; end = t + PERIOD
            check = [f"ld a,(w) | {BUSY}", "or a", f"jp nz,w | hold_{name}_{i}", f"jp w | back_{name}_{i}"]
            self.wait(max(due - self.t, 0)); self.output(); left = end - self.t - self.cycles(check)
            self.wait(max(left + 10, 0)) # the last jump is not part of the loop
            for a in check: self.put(a)
        return periods

    def finish(self):
        for at, v in self.fix:
            n = self.labels[v] if v in self.labels else int(v, 0); self.out[at:at + 2] = n.to_bytes(2, "little")
        return bytes(self.out)


def driver():
    c = Code(); p = c.put
    for a in ("di", f"ld sp,w | {STACK}", f"ld hl,w | {RING}", "ld b,n | 0"): p(a)
    p("ld (hl),n | 0"); p("inc hl"); p("djnz back5") # 256 bytes of the ring
    for port, reg, v in ((0x4000, 0x2B, 0x80), (0x4002, 0xB6, 0xC0), (0x4000, 0x2A, 0x80)): # the sixth voice of the chip is what is written to 2A; it is heard left and right
        for at, x in ((port, reg), (port + 1, v)):
            c.label(f"w{port}{reg}{at}"); p("ld a,(w) | 0x4000"); p("or a"); p(f"jp m,w | w{port}{reg}{at}"); p(f"ld a,n | {x}"); p(f"ld (w),a | {at}")
    for a in ("exx", "ld hl,w | 0x4001", f"ld bc,w | {RING}", "ld d,n | 0x80", "exx", "ld a,n | 128", f"ld (w),a | {WRITE}", "jp w | main"): p(a)
    count = {}
    # ahead = write - read. Is there room for a block?
    count["main"] = c.node("main", [["exx", "ld a,c", "exx", f"ld hl,w | {WRITE}", "sub (hl)", "neg", f"cp n | {256 - BLOCK - 8}", "jp nc,w | full"]], ["jp w | clear"])
    count["full"] = c.node("full", [], ["jp w | main"])
    count["clear"] = c.node("clear", [[f"ld a,(w) | {WRITE}", "ld l,a", f"ld h,n | {RING >> 8}"]] + [["xor a"] + ["ld (hl),a", "inc l"] * 8] * (BLOCK // 8), [f"ld ix,w | {VOICES}", "jp w | voice"])
    count["voice"] = c.node("voice", [["ld a,ixl", f"cp n | {(VOICES & 255) + 64}", "jp z,w | on"], ["ld a,(ix+d) | 7", "or a", "jp nz,w | start"], ["ld a,(ix+d) | 5", "or a", "jp z,w | next"]], ["jp w | mix"])
    count["on"] = c.node("on", [[f"ld a,(w) | {WRITE}", f"add a,n | {BLOCK}", f"ld (w),a | {WRITE}"]], ["jp w | main"])
    copy = [[f"ld a,(ix+d) | {8 + i}", f"ld (ix+d),a | {i}"] for i in range(5)]
    count["start"] = c.node("start", [["xor a", "ld (ix+d),a | 7"]] + copy + [["ld a,(ix+d) | 14", "ld (ix+d),a | 6"], ["ld a,n | 1", "ld (ix+d),a | 5"]], ["jp w | mix"])
    c.node("again", copy, ["jp w | next"])
    count["next"] = c.node("next", [["ld de,w | 16", "add ix,de"]], ["jp w | voice"])
    one = lambda half, i: [f"ld c,{half}", "ld a,(bc)", "add a,(hl)", f"jp po,w | ok{i}{half}", "ld a,n | 0x7F", "adc a,n | 0", f"@ok{i}{half}", "ld (hl),a", "inc l"]
    bank = ["ld hl,w | 0x6000", "ld a,(ix+d) | 2"] + ["ld (hl),a", "rrca"] * 8 + ["xor a", "ld (hl),a"]
    atoms = [bank, ["ld l,(ix+d) | 0", "ld h,(ix+d) | 1", "ld sp,hl"], [f"ld a,(w) | {WRITE}", "ld l,a", f"ld h,n | {RING >> 8}", "ld b,(ix+d) | 6"]]
    for i in range(BLOCK // 2):
        if i % 4 == 0: atoms.append(["hold"])
        atoms += [["pop de"] + one("e", i), one("d", i)]
    atoms += [["ld l,(ix+d) | 0", "ld h,(ix+d) | 1", f"ld de,w | {BLOCK}", "add hl,de", "ld (ix+d),l | 0", "ld (ix+d),h | 1"], ["ld a,h", "or a", "jp z,w | bank"]]
    count["mix"] = mix_node(c, atoms)
    count["bank"] = c.node("bank", [["ld a,n | 0x80", "ld (ix+d),a | 1", "ld a,(ix+d) | 2", "add a,n | 1", "ld (ix+d),a | 2"]], ["jp w | count"])
    count["count"] = c.node("count", [["ld l,(ix+d) | 3", "ld h,(ix+d) | 4", "dec hl", "ld (ix+d),l | 3", "ld (ix+d),h | 4", "ld a,h", "or l", "jp nz,w | next"], ["ld a,(ix+d) | 13", "or a", "jp nz,w | again"], ["xor a", "ld (ix+d),a | 5"]], ["jp w | next"])
    code = c.finish(); assert len(code) <= STACK - 32, len(code)
    volumes = bytes((round((s - 256 if s > 127 else s) * (v + 1) / 16)) & 255 for v in range(16) for s in range(256))
    work = count["main"] + count["clear"] + count["on"] + count["voice"] + 4 * (count["voice"] + count["next"] + count["mix"] + count["count"])
    return code, volumes, work


def mix_node(c, atoms):
    """The @labels are inside of atoms: put() knows nothing of them, so they are taken care of here."""
    put, cycles = c.put, c.cycles
    c.put = lambda a: c.label(a[1:]) if a[0] == "@" else (put(a), setattr(c, "t", c.t - 14) if a == "adc a,n | 0" else None)[0]
    c.cycles = lambda atom: cycles([a for a in atom if a[0] != "@"]) - 14 * ("adc a,n | 0" in atom) # what is too loud takes 14 more, seldom
    n = c.node("mix", atoms, ["jp w | count"]); c.put, c.cycles = put, cycles
    return n


if __name__ == "__main__":
    code, volumes, work = driver(); print(len(code), "bytes;", work, "of", BLOCK, "periods at most")
