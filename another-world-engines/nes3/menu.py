"""menu.py CORE GAME LABELS OUT: the start screen: begins, reaches the first stage, is switched off and on, goes on. The core runs twice, so this starts itself again."""
import sys, os, subprocess
if len(sys.argv) == 5:
    ok = True
    for w in ("first", "second", "third", *map(str, range(3, 9))): ok = subprocess.run([sys.executable, __file__, *sys.argv[1:], w]).returncode == 0 and ok
    sys.exit(not ok)
which = sys.argv.pop(); out = sys.argv[4]
s = open('consoles/nes3/watch.py').read(); i = s.index("last3 = []"); sys.argv = sys.argv[:5] + ["1"]; exec(s[:i])
core.retro_get_memory_size.restype = C.c_size_t; n = core.retro_get_memory_size(0); sav = core.retro_get_memory_data(0); f = out / "save.bin"; print(which, "battery memory", n)
def go(k, *b): held.clear(); held.update(b); [core.retro_run() for _ in range(k)]; held.clear()
def shot(name): Image.fromarray(picture()).save(out / f"{name}.png")
B_, A_, SEL, START, UP, DOWN, LEFT, RIGHT = 0, 8, 2, 3, 4, 5, 6, 7
if which == "first":
    go(90); shot("1-start"); assert at("choice") == 0; go(200); go(5, START); go(60); assert at("part_now") == 1, at("part_now"); shot("2-prologue"); go(4, START); go(30); a = at("ticks", 2); go(30); assert at("ticks", 2) == a; go(4, START); go(30); assert at("ticks", 2) != a
    for _ in range(12): go(6, B_); go(20)
    assert at("part_now") == 2, at("part_now"); go(120); shot("3-stage1"); f.write_bytes(C.string_at(sav, n))
elif which.isdigit():                    # every stage that can have been reached; the demo has none of these, and offers nothing then
    p = int(which); b = bytearray(f.read_bytes()); i = b.index(b"BTF3\x02\xfd"); b[i + 4:i + 6] = bytes([p, p ^ 255]); C.memmove(sav, bytes(b), n); core.retro_reset(); go(90)
    if at("choice") == 0: print("not offered"); sys.exit(0)
    go(5, START); go(200); assert at("part_now") == p, at("part_now"); a = at("shown", 2); go(100); assert at("shown", 2) > a + 20; shot("7-" + which)
    if p == 8:                           # held to the end of the ending: the start screen waits, whatever is held, and offers a new game first
        go(400, B_); assert at("choice") == 1; go(200); a = at("ticks", 2); go(60); assert at("ticks", 2) == a; shot("8-after")
        go(60, UP); go(60); assert at("choice") == 2; go(5, DOWN); go(60); assert at("choice") == 1; go(5, START); go(60); assert at("part_now") == 1, at("part_now")
else:
    C.memmove(sav, f.read_bytes(), n); core.retro_reset(); go(90); assert at("choice") == 2, at("choice"); shot("4-continue"); go(5, UP); go(60); assert at("choice") == 1; shot("5-new")
    if which == "second": go(5, SEL); go(60); assert at("choice") == 2
    go(5, START); go(60); assert at("part_now") == (2 if which == "second" else 1), at("part_now"); shot("6-" + which)
print(which, "ok")
