#!/usr/bin/env python3
"""Turn data/ into files an unmodified Another World engine can play.

usage: port_to_original.py [--memory KB] [DATA_DIR] [OUT_DIR]

Our engine has grown a few things the 1991 one does not have. This works on the
finished game data, not on the generators, so it can be run again after any
change to the game. docs/ORIGINAL_ENGINE.md explains each step.
"""
import argparse
import json
import math
import pickle
import struct
import sys
import zlib
from multiprocessing import Pool
from pathlib import Path

from strips import choices

ROOT = Path(__file__).resolve().parent.parent
SOUND, PALETTE, BYTECODE, SHAPES, SHARED = 0, 3, 4, 5, 6  # resource types
SHARED_ID = 0x11            # the actors, for the parts that have them
ENTRIES = 146               # as many resources as the original has
SEGMENT = 0xFFF0            # the DOS program rounds sizes up to 16 in 16 bits; over this they wrap to nothing
SPARE = 16 * 1024           # the most memory to spend on better outlines, a part
VIDEO_MEMORY = 32 * 1024    # what an engine keeps back out of its one block
VAR_STAGE, VAR_MIRROR, VAR_PAUSE = 0x31, 0xF1, 0xFF
ENGINE_VARS = {0x29, 0x3C, 0x54, 0x67, 0xBC, 0xC6, 0xC9, 0xDA, 0xDB, 0xDC, 0xDE, 0xE2, 0xE4, 0xE5, 0xF1, 0xF2, 0xF4, 0xF7} | set(range(0xF9, 0x100))

# part: (palettes, bytecode, scene shapes, shared shapes?) as the engines have it
OURS = {16001 + n: (0x17 + 3 * n, 0x18 + 3 * n, 0x19 + 3 * n) for n in range(8)}
STOCK = {p: ids + (p in (16002, 16003, 16004, 16006, 16007),) for p, ids in OURS.items()}
STOCK[16008] = (0x7D, 0x7E, 0x7F, False)
DEMO_SLOTS = (16003, 16004, 16006)  # the parts for which the DOS demo's program loads the actors
DEMO_MEMORY = 520           # KB the demo is sure to have under DOS; it had 527 when measured
BOOT = (0x14, 0x15, 0x16)   # part 16000, where the DOS program starts
INTRO, ENDING = 16001, 16008
SKIPPED_PALETTES = {10, 16}  # rawgl ignores these two in part 16001

# What a note number means. Ours is Sound's table in src/engine/vm.cpp; theirs is
# the one in the original program. They are not alike, so sounds are resampled.
OUR_PERIODS = [0x0000, 0x0DFA, 0x0D2D, 0x0C65, 0x0BA3, 0x0AE8, 0x0A33, 0x0985, 0x08DD, 0x083B, 0x07DF, 0x0722, 0x06CE, 0x066D,
               0x05FD, 0x05B4, 0x054C, 0x04ED, 0x0494, 0x0446, 0x03F4, 0x03B4, 0x036C, 0x0324, 0x02F8, 0x02BA, 0x027E, 0x0242,
               0x0214, 0x01EE, 0x01B8, 0x0182, 0x0159, 0x0137, 0x010C, 0x00DE, 0x00C1, 0x00AA, 0x0091, 0x007B]
THEIR_PERIODS = [1076, 1016, 960, 906, 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453, 428, 404, 381, 360,
                 339, 320, 302, 285, 269, 254, 240, 226, 214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113]
EGA = [(0, 0, 0), (0, 0, 10), (0, 10, 0), (0, 10, 10), (10, 0, 0), (10, 0, 10), (10, 5, 0), (10, 10, 10),
       (5, 5, 5), (5, 5, 15), (5, 15, 5), (5, 15, 15), (15, 5, 5), (15, 5, 15), (15, 15, 5), (15, 15, 15)]


class PortError(Exception):
    pass


def word(b, at):
    return b[at] << 8 | b[at + 1]


# --- resources ---------------------------------------------------------------

def read_resources(data_dir):
    table = (data_dir / "memlist.bin").read_bytes()
    out = {}
    for i in range(len(table) // 20):
        state, kind = table[i * 20], table[i * 20 + 1]
        if state == 0xFF:
            break
        bank, (offset, packed, size) = table[i * 20 + 7], struct.unpack(">III", table[i * 20 + 8:i * 20 + 20])
        if packed != size:
            raise PortError(f"resource {i} is packed; the generators do not do that")
        out[i] = (data_dir / f"bank{bank:02x}").read_bytes()[offset:offset + size]
    return out


def write_resources(resources, out_dir):
    """resources: {id: (type, rank, bank, data)}. Equal data in a bank is stored once."""
    banks, placed, table = {}, {}, bytearray()
    for i in range(ENTRIES):
        if i not in resources:
            table += bytes(20)
            continue
        kind, rank, bank, data = resources[i]
        if len(data) > SEGMENT:
            raise PortError(f"resource {i:#x} is {len(data)} bytes, over 64 KB")
        if (bank, data) not in placed:
            buf = banks.setdefault(bank, bytearray())
            placed[bank, data] = len(buf)
            buf += data + bytes(len(data) & 1)
        table += struct.pack(">BBIBBIII", 0, kind, 0, rank, bank, placed[bank, data], len(data), len(data))
    table += b"\xff" * 20  # the DOS program looks for two of them
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "memlist.bin").write_bytes(table)
    for bank, buf in banks.items():
        (out_dir / f"bank{bank:02x}").write_bytes(buf)


# --- shapes ------------------------------------------------------------------
# A polygon is its own bytes. A group is (x, y, ((shape, dx, dy, colour), ...)).
# Being plain values, equal shapes are equal, and are stored once.

# Blend modes of ours, seen only behind PRESS BUTTON TO RESTART: half way to black
# becomes black, and half way to white the original's own highlight.
COLOURS = {0x12: 0, 0x13: 0x10}


def read_shape(buf, at, cache):
    if at not in cache:
        first = buf[at]
        if first >= 0xC0:
            colour = first & 0x3F
            cache[at] = bytes([0xC0 | COLOURS.get(colour, colour)]) + bytes(buf[at + 1:at + 4 + 2 * buf[at + 3]])
        elif first & 0x3F == 2:
            p, children = at + 4, []
            for _ in range(buf[at + 3] + 1):
                offset, dx, dy, colour = word(buf, p), buf[p + 2], buf[p + 3], None
                p += 4
                if offset & 0x8000:
                    colour = COLOURS.get(buf[p] & 0x7F, buf[p] & 0x7F)
                    p += 2
                children.append((read_shape(buf, (offset & 0x7FFF) << 1, cache), dx, dy, colour))
            cache[at] = (buf[at + 1], buf[at + 2], tuple(children))
        else:
            raise PortError(f"no shape at {at:#x}")
    return cache[at]


def mirror(shape, cache):
    """What our engine draws for this shape when VAR_MIRROR is set.

    Returns (shape, shift): the mirrored shape has to be drawn shift pixels to
    the left, because half of an odd width rounds the other way.
    """
    if shape not in cache:
        if isinstance(shape, bytes):
            width, points = shape[1], bytearray(shape)
            for i in range(4, len(points), 2):
                if points[i] > width:
                    raise PortError("a vertex lies outside its polygon")
                points[i] = width - points[i]
            cache[shape] = bytes(points), width & 1
        else:
            gx, gy, children = shape
            flipped = []
            for child, dx, dy, colour in children:
                new, shift = mirror(child, cache)
                flipped.append((new, gx - dx - shift, dy, colour))
            origin = max(0, -min(x for _, x, _, _ in flipped))
            moved = tuple((c, x + origin, y, colour) for c, x, y, colour in flipped)
            if origin > 255 or max(x for _, x, _, _ in moved) > 255:
                raise PortError("a shape is too wide to mirror")
            cache[shape] = (origin, gy, moved), 0
    return cache[shape]


def mirrored(shape, cache):
    new, shift = mirror(shape, cache)
    return (1, 0, ((new, 0, 0, None),)) if shift else new


class Segment:
    """Up to 64 KB of shapes. Polygons go in as the strips the original can fill.

    strips: {polygon: [(strip, pixels wrong), ...]}, shortest first.
    """

    def __init__(self, strips, shapes=(), start=0):
        self.strips, self.start, self.size = strips, start, start
        self.roots, self.held = [], {}  # held keeps its order
        for s in shapes:
            self.add(s, force=True)

    def cost(self, shape, choice=0):
        if isinstance(shape, bytes):
            return len(self.strips[shape][choice][0])
        return 4 + sum(4 if colour is None else 6 for _, _, _, colour in shape[2])

    def add(self, shape, force=False):
        new, todo = {}, [shape]
        while todo:
            s = todo.pop()
            if s not in self.held and s not in new:
                new[s] = 0
                if not isinstance(s, bytes):
                    todo += [child for child, _, _, _ in s[2]]
        cost = sum(map(self.cost, new))
        if not force and self.size + cost > SEGMENT:
            return False
        self.held.update(new)
        self.size += cost
        self.roots.append(shape)
        return True

    def fits(self):
        return self.size <= SEGMENT

    def refine(self, room):
        """Spend what room there is on better outlines, small shapes first: a pixel
        out of place spoils a bubble, and nobody sees it on a cliff."""
        room = min(room, SEGMENT - self.size)
        steps = []
        for s in self.held:
            if isinstance(s, bytes):
                c = self.strips[s]
                for k in range(1, len(c)):
                    more = len(c[k][0]) - len(c[0][0])
                    area = (s[1] + 1) * (s[2] + 1)
                    steps.append(((c[0][1] - c[k][1]) / more / area, more, k, s))
        for _, more, k, s in sorted(steps, key=lambda t: -t[0]):
            extra = self.cost(s, k) - self.cost(s, self.held[s])
            if 0 < extra <= room:
                self.held[s] = k
                self.size += extra
                room -= extra

    def lay_out(self):
        """Returns (bytes, {shape: offset})."""
        offsets, at, out = {}, self.start, bytearray(self.start)
        for s, k in self.held.items():
            offsets[s] = at
            at += self.cost(s, k)
        for s, k in self.held.items():
            if isinstance(s, bytes):
                out += self.strips[s][k][0]
            else:
                out += bytes([2, s[0], s[1], len(s[2]) - 1])
                for child, dx, dy, colour in s[2]:
                    out += struct.pack(">HBB", offsets[child] >> 1 | (0 if colour is None else 0x8000), dx, dy)
                    if colour is not None:
                        out += bytes([colour, 0])
        assert len(out) == at == self.size
        return bytes(out), offsets

    def wrong(self):
        return sum(self.strips[s][k][1] for s, k in self.held.items() if isinstance(s, bytes))


# --- bytecode ----------------------------------------------------------------

LENGTHS = {0x00: 4, 0x01: 3, 0x02: 3, 0x03: 4, 0x04: 3, 0x05: 1, 0x06: 1, 0x07: 3, 0x08: 4, 0x09: 4, 0x0B: 3, 0x0C: 4, 0x0D: 2,
           0x0E: 3, 0x0F: 3, 0x10: 2, 0x11: 1, 0x12: 6, 0x13: 3, 0x14: 4, 0x15: 4, 0x16: 4, 0x17: 4, 0x18: 6, 0x19: 3, 0x1A: 6}
MOV_CONST, MOV, CALL, RET, YIELD, JMP, TASK, LOOP, COND, SET_PALETTE, REMOVE = 0, 1, 4, 5, 6, 7, 8, 9, 0x0A, 0x0B, 0x11
PLAY_SOUND, LOAD, SHOW = 0x18, 0x19, 0x10
PAGES = {0x0D: 1, 0x0E: 1, 0x0F: 2}    # opcodes that take pages, and how many
JUMPS = {CALL, JMP, TASK, LOOP, COND}  # all of them end in an address
VAR_ARGS = {0: (1,), 1: (1, 2), 2: (1, 2), 3: (1,), 9: (1,), 0x13: (1, 2), 0x14: (1,), 0x15: (1,), 0x16: (1,), 0x17: (1,)}


class Ins:
    """One instruction. target is where it was going; shape is what it draws."""

    def __init__(self, pc, raw):
        self.pc, self.raw = pc, bytearray(raw)
        op = raw[0]
        self.op = op if op < 0x40 else None
        self.target = word(raw, len(raw) - 2) if self.op in JUMPS else None
        self.actor = 0x40 <= op < 0x80 and op & 3 == 3
        self.offset = None
        if op & 0x80:
            self.offset = (word(raw, 0) & 0x7FFF) << 1
        elif op & 0x40:
            self.offset = word(raw, 1) << 1 & 0xFFFF
        self.shape = None

    def variables(self):
        r, op = self.raw, self.raw[0]
        if self.op == COND:
            return {r[2], r[3]} if r[1] & 0x80 else {r[2]}
        if self.op is not None:
            return {r[i] for i in VAR_ARGS.get(self.op, ())}
        out, at = set(), 3
        if 0x40 <= op < 0x80:
            for wide, var in ((0x20, 0x10), (0x08, 0x04)):
                if not op & wide and op & var:
                    out.add(r[at])
                at += 1 if op & (wide | var) else 2
            if op & 3 == 1:
                out.add(r[at])
        return out

    def zoomed(self):
        return 0x40 <= self.raw[0] < 0x80 and self.raw[0] & 3 in (1, 2)

    def drawing(self, offset, actor):
        """The same drawing instruction, for a shape elsewhere."""
        raw = bytearray(self.raw)
        if raw[0] & 0x80:
            if actor:
                raise PortError("this drawing instruction cannot reach the actors")
            raw[0:2] = struct.pack(">H", 0x8000 | offset >> 1)
        else:
            raw[1:3] = struct.pack(">H", offset >> 1)
            if actor and self.zoomed():
                raise PortError("actors cannot be zoomed")
            if actor:
                raw[0] |= 3
            elif raw[0] & 3 == 3:
                raw[0] &= ~3
        return bytes(raw)


def read_code(code):
    out, pc = [], 0
    while pc < len(code):
        op = code[pc]
        if op & 0x80:
            size = 4
        elif op & 0x40:
            size = 5 + (not op & 0x30) + (not op & 0x0C) + (op & 3 in (1, 2))
        elif op == COND:
            size = 7 if code[pc + 1] & 0xC0 == 0x40 else 6
        elif op in LENGTHS:
            size = LENGTHS[op]
        else:
            raise PortError(f"unknown opcode {op:#x} at {pc:#x}")
        out.append(Ins(pc, code[pc:pc + size]))
        pc += size
    starts = {i.pc for i in out}
    for i in out:
        if i.target is not None and i.target not in starts:
            raise PortError(f"the jump at {i.pc:#x} lands inside an instruction")
    return out


def assemble(items):
    """items: labels ('at', name), jumps ('to', bytes, name) and plain bytes."""
    where, pc = {}, 0
    for item in items:
        if isinstance(item, tuple) and item[0] == "at":
            where[item[1]] = pc
        else:
            pc += len(item) if isinstance(item, bytes) else len(item[1]) + 2
    if pc > 0xFFF0:
        raise PortError(f"{pc} bytes of bytecode, over 64 KB")
    return b"".join(item if isinstance(item, bytes) else item[1] + struct.pack(">H", where[item[2]])
                    for item in items if isinstance(item, bytes) or item[0] == "to")


def mirror_states(code):
    """For each drawing instruction, whether VAR_MIRROR can be 0 (1), set (2) or either (3)."""
    index = {ins.pc: n for n, ins in enumerate(code)}
    if not any(i.op in (MOV_CONST, MOV) and i.raw[1] == VAR_MIRROR for i in code):
        return {}
    for i in code:
        if VAR_MIRROR in i.variables() and i.op not in (MOV_CONST, MOV):
            raise PortError("VAR_MIRROR is used in a way the port does not follow")
    seen, returns = {}, {}
    changed = True

    def run(entry, state):
        nonlocal changed
        routine, todo = (entry, state), [(index[entry], state)]
        returns.setdefault(routine, 0)
        done = set()
        while todo:
            n, s = todo.pop()
            if (n, s) in done or n >= len(code):
                continue
            done.add((n, s))
            i = code[n]
            if seen.get(n, 0) | s != seen.get(n, 0):
                seen[n] = seen.get(n, 0) | s
                changed = True
            if i.op == MOV_CONST and i.raw[1] == VAR_MIRROR:
                s = 2 if word(i.raw, 2) else 1
            elif i.op == MOV and i.raw[1] == VAR_MIRROR:
                s = 3
            if i.op == RET:
                if returns[routine] | s != returns[routine]:
                    returns[routine] |= s
                    changed = True
            elif i.op == JMP:
                todo.append((index[i.target], s))
            elif i.op == CALL:
                pending.add((i.target, s))
                after = returns.get((i.target, s), 0)
                if after:
                    todo.append((n + 1, after))
            elif i.op != REMOVE:
                if i.op in (COND, LOOP):
                    todo.append((index[i.target], s))
                elif i.op == TASK:
                    pending.add((i.target, 3 if yields_mirrored() else 1))
                todo.append((n + 1, s))

    def yields_mirrored():
        return any(s & 2 for n, s in seen.items() if code[n].op == YIELD)

    pending = {(0, 1)}
    while changed:
        changed = False
        ran = set()
        while pending - ran:
            entry = (pending - ran).pop()
            ran.add(entry)
            run(*entry)
    return {code[n].pc: s for n, s in seen.items() if code[n].offset is not None}


# --- sound -------------------------------------------------------------------

def with_header(samples):
    samples += bytes(len(samples) & 1)
    return struct.pack(">HHI", len(samples) // 2, 0, 0) + samples


def our_rate(note):
    return 3546895 // (OUR_PERIODS[note] * 2) if 0 < note < 40 else 22050


def their_rate(note):
    return 3579546 / THEIR_PERIODS[note]


def resample(samples, old, new):
    """The same sound at another rate, by way of its spectrum."""
    import numpy as np
    x = np.frombuffer(samples, dtype=np.int8).astype(float)
    n = max(2, round(len(x) * new / old) & ~1)
    if n < len(x):
        y = np.fft.irfft(np.fft.rfft(x)[:n // 2 + 1], n) * (n / len(x))
    else:
        y = np.fft.irfft(np.fft.rfft(x), n) * (n / len(x))
    return np.clip(np.round(y), -128, 127).astype(np.int8).tobytes()


class Sample:
    """A sound, and the note it is stored for. Its other notes keep their distance."""

    def __init__(self, samples, played):
        self.samples, self.played = samples, sorted(played) or [39]
        self.base = min(self.played, key=lambda n: abs(our_rate(n) - 14418))
        # the best rate that is no higher than ours: there is nothing to gain above it
        self.note = max((n for n in range(40) if their_rate(n) <= our_rate(self.base)), default=0)
        self.render()

    def render(self):
        self.data = with_header(resample(self.samples, our_rate(self.base), their_rate(self.note)))

    def notes(self):
        """{our note: theirs}"""
        scale = their_rate(self.note) / our_rate(self.base)
        return {n: min(range(40), key=lambda k: abs(math.log(their_rate(k) / (our_rate(n) * scale)))) for n in self.played}

    def shrink(self):
        self.note -= 1
        self.render()


def make_strips(parts):
    polygons, todo, seen = {}, [s for p in parts for s in p.shapes(False) + p.shapes(True) + list(p.flipped.values())], set()
    while todo:
        s = todo.pop()
        if s not in seen:
            seen.add(s)
            if isinstance(s, bytes):
                polygons[s] = None
            else:
                todo += [child for child, _, _, _ in s[2]]
    # The search takes a while and most polygons are the same as last time.
    cache = ROOT / ".dev" / f"strips-{zlib.crc32((ROOT / 'tools' / 'strips.py').read_bytes()):08x}.pickle"
    known = pickle.loads(cache.read_bytes()) if cache.exists() else {}
    new = [s for s in polygons if s not in known]
    if new:
        with Pool() as pool:
            known.update(zip(new, pool.map(choices, new, chunksize=64)))
        cache.parent.mkdir(exist_ok=True)
        cache.write_bytes(pickle.dumps(known))
    return {s: known[s] for s in polygons}


# --- the port ----------------------------------------------------------------

class Part:
    def __init__(self, number, resources):
        palettes, code, scenes = OURS[number]
        self.number, self.palettes = number, resources[palettes]
        self.code = read_code(resources[code])
        caches = {}
        for i in self.code:
            if i.offset is not None:
                which = SHARED_ID if i.actor else scenes
                i.shape = read_shape(resources[which], i.offset, caches.setdefault(which, {}))
            if i.op == 0x12:
                raise PortError("drawString would show the original game's words")
            if i.op == LOAD and word(i.raw, 1) == 0:
                raise PortError("updateResources 0 is not supported")
        self.sounds = sorted({word(i.raw, 1) for i in self.code if i.op == LOAD and word(i.raw, 1) < 16000})
        self.mirror = mirror_states(self.code)
        flips = {}
        self.flipped = {}
        for i in self.code:
            if self.mirror.get(i.pc, 1) & 2:
                if i.zoomed():
                    raise PortError("a zoomed shape is mirrored")
                self.flipped[i.pc] = mirrored(i.shape, flips)

    def shapes(self, actors):
        return [i.shape for i in self.code if i.shape is not None and i.actor == actors]


def convert_palettes(raw, renumber, chosen):
    """VGA palettes, then the EGA ones the DOS game keeps after them: as chosen by ega_palettes.py, or the nearest colours."""
    raw = raw[:1024] + bytes(1024 - len(raw[:1024]))
    old = [raw[i * 32:i * 32 + 32] for i in range(32)]
    new = list(old)
    for a, b in renumber.items():
        new[b] = old[a]
    vga, ega = b"".join(new), bytearray()
    for i in range(0, 1024, 2):
        c, mine = word(vga, i), chosen.get(vga[i & ~31:(i & ~31) + 32].hex())
        rgb = c >> 8 & 15, c >> 4 & 15, c & 15
        best = int(mine[i % 32 // 2], 16) if mine else min(range(16), key=lambda k: sum((a - b) ** 2 for a, b in zip(rgb, EGA[k])))
        ega += struct.pack(">H", best << 12 | c & 0xFFF)
    return vga + bytes(ega)


def renumber_palettes(part):
    used = {i.raw[1] for i in part.code if i.op == SET_PALETTE}
    if max(used) > 31:
        raise PortError("there are 32 palettes to a part")
    if part.number != INTRO:
        return {}
    free = [n for n in range(32) if n not in used and n not in SKIPPED_PALETTES]
    return {n: free.pop(0) for n in sorted(used & SKIPPED_PALETTES)}


def spare_page(part):
    """Where a part's page 2 goes.

    We draw and show pages 0 and 1, and have 2 and 3 to spare; the original shows 1
    and 2 and has 0 and 3. So a picture kept on page 2 is kept on page 0 instead.
    (Stage 5 needs page 0, and moves the display to 1 and 2 by itself.)
    """
    kept = {i.raw[1] & 0x3F for i in part.code if i.op in (0x0D, 0x0F)}
    if {0, 2} <= kept:
        raise PortError(f"part {part.number} keeps pictures on both page 0 and page 2")
    return 0 if 2 in kept else 2


def convert_code(part, offsets, actor_offsets, palettes, sound_ids, notes, mark, demo):
    silent = struct.pack(">BHBBB", PLAY_SOUND, sound_ids[part.sounds[0]], 1, 0, 0)[:-1] if part.sounds else None
    items, spare = [], spare_page(part)

    def cond(op, var, value, label):
        items.append(("to", bytes([COND, op, var, value]), label))

    def go(number):
        items.append(bytes([LOAD]) + struct.pack(">H", number) + bytes([YIELD]))

    def draw(ins, shape):
        return ins.drawing(offsets[shape], False) if shape in offsets else ins.drawing(actor_offsets[shape], True)

    if part.number == ENDING:
        # The C key brings any engine here, the original's password screen. Unless
        # stage 6 sent us, go back to the start of the stage being played.
        cond(0, mark, 1, "ending")
        for stage in range(1, 7):
            cond(1, VAR_STAGE, stage, f"not{stage}")
            go(INTRO + stage)
            items.append(("at", f"not{stage}"))
        go(INTRO)
        items.append(("at", "ending"))
        items.append(bytes([MOV_CONST, mark, 0, 0]))
    if demo and part.number == INTRO + 2:
        # Only passing through on the way to Stage 1 (see the end of the loop below)
        cond(1, mark, 1, "stay")
        items.append(bytes([MOV_CONST, mark, 0, 0]))
        go(INTRO + 1)
        items.append(("at", "stay"))
    for i in part.code:
        items.append(("at", i.pc))
        raw = bytes(i.raw)
        if i.shape is not None:
            plain = draw(i, i.shape)
            state = part.mirror.get(i.pc, 1)
            if state & 2:
                turned = draw(i, part.flipped[i.pc])
                if state == 2:
                    items.append(turned)
                    continue
                cond(0, VAR_MIRROR, 0, f"plain{i.pc}")
                items.append(turned)
                items.append(("to", bytes([JMP]), f"drawn{i.pc}"))
                items += [("at", f"plain{i.pc}"), plain, ("at", f"drawn{i.pc}")]
            else:
                items.append(plain)
        elif i.target is not None:
            items.append(("to", raw[:-2], i.target))
        elif i.op == MOV_CONST and i.raw[1] == VAR_PAUSE:
            # every picture is up for two of our 50 Hz ticks
            items.append(bytes([MOV_CONST, VAR_PAUSE, 0, 2]))
        elif i.op in PAGES:
            items.append(bytes([i.op]) + bytes(spare if v == 2 else 0x80 | spare if v == 0x82 else v for v in raw[1:1 + PAGES[i.op]]) + raw[1 + PAGES[i.op]:])
        elif i.op == SHOW and raw[1] == 0:
            items.append(bytes([SHOW, 2]))
        elif i.op == SET_PALETTE:
            items.append(bytes([SET_PALETTE, palettes.get(raw[1], raw[1]), raw[2]]))
        elif i.op == PLAY_SOUND and (raw[4] == 0 or word(raw, 1) == 0):
            # only a sound that is loaded can stop a channel
            if silent:
                items.append(silent + raw[5:6])
        elif i.op == PLAY_SOUND:
            sound = word(raw, 1)
            items.append(struct.pack(">BHB", PLAY_SOUND, sound_ids[sound], notes[sound][raw[3]]) + raw[4:])
        elif i.op == LOAD:
            number = word(raw, 1)
            if number == ENDING:
                items.append(bytes([MOV_CONST, mark, 0, 1]))
            if demo and number == INTRO + 1:
                # The demo does not load the actors for Stage 1. Going by way of Stage 2,
                # where it does, leaves its pointer to them where Stage 1 has them.
                items.append(bytes([MOV_CONST, mark, 0, 1]))
                number = INTRO + 2
            items.append(struct.pack(">BH", LOAD, number if number >= 16000 else sound_ids[number]))
        else:
            items.append(raw)
    return assemble(items)


def fit_sounds(parts, fixed, resources, budget):
    """Lower the rate of the longest sounds until every part fits in memory."""
    played = {s: set() for p in parts for s in p.sounds}
    for part in parts:
        for i in part.code:
            if i.op == PLAY_SOUND and i.raw[4]:
                sound = word(i.raw, 1)
                if sound not in part.sounds:
                    raise PortError(f"part {part.number} plays sound {sound} without loading it")
                played[sound].add(i.raw[3])
    samples = {s: Sample(resources[s], notes) for s, notes in played.items()}
    lowered = set()
    for part in parts:
        while (total := fixed[part.number] + sum(in_memory(len(samples[s].data)) for s in part.sounds)) > budget:
            choice = [s for s in part.sounds if len(samples[s].played) == 1 and samples[s].note > 0]
            if not choice:
                raise PortError(f"part {part.number} needs {total:,} bytes and there are {budget:,}")
            longest = max(choice, key=lambda s: len(samples[s].data))
            samples[longest].shrink()
            lowered.add(longest)
    return samples, lowered


def place_shapes(parts, strips):
    """Which shapes go in each part's own segment, which in the one the actors are in.

    Returns ({part: own segment}, the shared segment, {part: what else its second one needs}).
    """
    own, spilt, shared, left = {}, {}, {}, []
    for p in parts:
        # only the second kind of drawing instruction, unzoomed, can reach the second segment
        fixed = [i.shape for i in p.code if i.shape is not None and not i.actor and (i.raw[0] & 0x80 or i.zoomed())]
        own[p.number] = Segment(strips, fixed)
        if not own[p.number].fits():
            raise PortError(f"part {p.number}'s scenes come to {own[p.number].size} bytes, over 64 KB")
        spilt[p.number] = [s for s in dict.fromkeys(p.shapes(False)) if s not in own[p.number].held and not own[p.number].add(s)]
    sharing = [p for p in parts if STOCK[p.number][3]]
    for p in sharing:
        for s in p.shapes(True):
            shared.setdefault(s, set()).add(p.number)
        left += spilt[p.number]
    for p in sharing:
        # mirrored shapes go in the part that needs them, and what does not fit is shared
        left += [s for s in dict.fromkeys(p.flipped.values()) if not own[p.number].add(s)]
    actors = Segment(strips, list(shared) + left)
    if not actors.fits():
        # give parts with room to spare the actors nobody else uses
        for s, users in list(shared.items()):
            if len(users) == 1 and own[min(users)].add(s):
                del shared[s]
        actors = Segment(strips, list(shared) + left)
    if not actors.fits():
        raise PortError(f"the actors come to {actors.size} bytes, over 64 KB, with nowhere to move them")
    return own, actors, spilt


def in_memory(size):
    """What the DOS program sets aside for a resource."""
    return (size + 15) // 16 * 16 + 16


def port(data_dir, out_dir, memory, demo=False, refine=True):
    """Returns {our number of a sound: theirs}. Without refine, outlines take the least room rather than the most."""
    if demo:
        for n, ids in STOCK.items():
            STOCK[n] = ids[:3] + (n in DEMO_SLOTS,)
    budget = memory * 1024 - (0 if demo else VIDEO_MEMORY)  # the DOS program draws in the video card's own memory
    resources = read_resources(data_dir)
    parts = [Part(n, resources) for n in OURS]
    used = set().union(*(i.variables() for p in parts for i in p.code))
    mark = next(v for v in range(0xE0, 0, -1) if v not in used | ENGINE_VARS)
    out, sizes, notices = {}, {}, []

    # Shapes. Parts with a slot for the actors share them; the others carry their own.
    strips = make_strips(parts)
    for small in range(100, -1, -4) if refine else (0,):
        # Polygons of up to so many pixels are to be exact, whatever it costs. The
        # more the better, but it all has to fit.
        exact = {s: c[-1:] if (s[1] + 1) * (s[2] + 1) <= small else c for s, c in strips.items()}
        try:
            own, actor_segment, spilt = place_shapes(parts, exact)
            strips = exact
            break
        except PortError:
            if small == 0:
                raise
    if refine:
        actor_segment.refine(SEGMENT)
    actors, actor_offsets = actor_segment.lay_out()
    scenes, where, front = {}, {}, {}  # front: shapes hidden behind a part's palettes
    for p in parts:
        n = p.number
        where[n] = actor_offsets
        if not STOCK[n][3]:
            if p.flipped:
                raise PortError(f"part {n} mirrors shapes and has no slot for actors")
            both = Segment(strips, p.shapes(False) + p.shapes(True))
            if both.fits():
                own[n] = both
            elif n == INTRO:
                raise PortError(f"the prologue's shapes come to {both.size} bytes, over 64 KB")
            else:
                # The engine only sets its actor pointer in parts that have a slot for
                # them, and leaves it alone otherwise: it still points at the bottom of
                # memory, where the highest rank is loaded. Here that is the palettes,
                # so the actors follow them there.
                behind = Segment(strips, p.shapes(True) + spilt[n], 2048)
                if refine:
                    behind.refine(SPARE)
                front[n], where[n] = behind.lay_out()
                notices.append(f"part {n} finds its actors behind its palettes, so it cannot be the first part played")
        if refine:
            own[n].refine(SPARE)
        scenes[n] = own[n].lay_out()

    sound_ids, free = {}, [i for i in range(1, ENTRIES) if i not in {SHARED_ID, *BOOT} and not any(i in ids[:3] for ids in STOCK.values())]
    everything = sorted({s for p in parts for s in p.sounds})
    for s in everything:
        if s in free:
            sound_ids[s] = s
            free.remove(s)
    for s in everything:
        if s not in sound_ids:
            sound_ids[s] = free.pop(0)

    def build(notes):
        return {p.number: convert_code(p, scenes[p.number][1], where[p.number], renumber_palettes(p), sound_ids, notes, mark, demo) for p in parts}

    # bytecode is the same length whatever the notes are
    ega = json.loads((ROOT / "tools" / "ega_palettes.json").read_text())
    codes = build({s: {n: 0 for n in range(256)} for s in everything})
    fixed = {}
    for p in parts:
        n, ids = p.number, STOCK[p.number]
        head = convert_palettes(p.palettes, renumber_palettes(p), ega.get(str(n - 16000), {})) + front.get(n, b"")[2048:]
        out[ids[0]] = (PALETTE, 0 if ids[3] else 255, 1, head)
        fixed[n] = in_memory(len(head)) + in_memory(len(codes[n])) + in_memory(len(scenes[n][0])) + (in_memory(len(actors)) if ids[3] else 0)
    sounds, lowered = fit_sounds(parts, fixed, resources, budget)
    codes = build({s: sound.notes() for s, sound in sounds.items()})
    for k, p in enumerate(parts):
        n, ids = p.number, STOCK[p.number]
        out[ids[1]] = (BYTECODE, 0, k + 2, codes[n])
        out[ids[2]] = (SHAPES, 0, k + 2, scenes[n][0])
        sizes[n] = fixed[n] + sum(in_memory(len(sounds[s].data)) for s in p.sounds)
    out[SHARED_ID] = (SHARED, 255, 0x0A, actors)
    for s, sound in sounds.items():
        out[sound_ids[s]] = (SOUND, 0, 0x0B, sound.data)
    for boot, intro in zip(BOOT, STOCK[INTRO]):
        out[boot] = out[intro]
    write_resources(out, out_dir)
    if demo:
        # It plays a recording in Stage 1 until a key is pressed. This one has nothing in it.
        (out_dir / "demo3.joy").write_bytes(bytes(1024))

    print(f"{'part':>6} {'code':>7} {'scenes':>7} {'in memory':>10}   of {budget:,}")
    for p in parts:
        print(f"{p.number:>6} {len(codes[p.number]):>7,} {len(scenes[p.number][0]):>7,} {sizes[p.number]:>10,}")
    held = [seg for seg in [*own.values(), actor_segment] if seg]
    polygons = sum(isinstance(s, bytes) for seg in held for s in seg.held)
    right = sum(isinstance(s, bytes) and seg.strips[s][k][1] == 0 for seg in held for s, k in seg.held.items())
    print(f"{right:,} of {polygons:,} polygons come out exactly; the others are up to a pixel out along an edge")
    print(f"polygons of up to {small} pixels are all exact")
    print(f"actors {len(actors):,} bytes; {len(lowered)} of {len(sounds)} sounds at a lower rate to fit")
    if demo:
        out_dir.with_suffix(".mark").write_text(f"{mark}\n")  # for the test: the variable that marks the way through Stage 2
    for line in notices:
        print("note: " + line)
    print(f"written to {out_dir}")
    return sound_ids


def main():
    ap = argparse.ArgumentParser(description="Make game files for an unmodified Another World engine.")
    ap.add_argument("data", nargs="?", type=Path, default=ROOT / "data")
    ap.add_argument("out", nargs="?", type=Path, default=ROOT / "dist" / "original")
    ap.add_argument("--memory", type=int, default=600, metavar="KB",
                    help="the engine's memory block: 600 suits all of them; 1024 is rawgl only, with every sound at full rate")
    ap.add_argument("--demo", action="store_true", help="for the program of the DOS demo, OOTWDEMO.EXE (it can have no more than 520 KB)")
    args = ap.parse_args()
    try:
        port(args.data, args.out, DEMO_MEMORY if args.demo else args.memory, args.demo)
    except PortError as e:
        sys.exit(f"cannot port: {e}")


if __name__ == "__main__":
    main()
