"""For consoles that draw from prepared shapes: how each shape is kept, so that the space there is saves the most time.

A shape can stay as polygons, be ready as lines, or be ready as tiles: in its one place, or for each way it can lie on
the tiles. What each costs in time is known, and how often each is drawn is counted from the recorded playthrough
(uses.cpp). Where much is drawn at once, time counts for more. What the playthrough does not show is drawn from lines
or polygons: slower, but the same.

What a prepared shape looks like, and what it costs, is each console's own: its ready.py, passed to these functions, has
W, H, runs(), fixed(), tiles(), live(), known(), lie(), slow(), time_of(), and the numbers TILES, BASE, BANK, TICK.
"""
import collections, random, re, struct, subprocess
import bake


def uses_of(out, keys_file, codes):
    """[(part, where, x, y, size, stretch of 100 ticks, times)]"""
    tool = out / "uses"; subprocess.run(["g++", "-O2", "-o", tool, bake.__file__.replace("bake.py", "uses.cpp")], check=True)
    files = []
    for i, c in enumerate(codes): files.append(out / f"code{i}"); files[-1].write_bytes(c)
    text = subprocess.run([tool, keys_file, *files], stdout=subprocess.PIPE, check=True, text=True).stdout
    return [tuple(map(int, l.split())) for l in text.splitlines()]


ELSEWHERE = 1000 # stretches from here on are not of the recording


def wandering(out, keys_file, codes, starts=range(1000, 25000, 1000), length=2000):
    """What is drawn when somebody leaves the recorded path: from each start on keys are pressed at random, always the same. Like uses_of()."""
    runs = [tuple(map(int, m)) for m in re.findall(r"\{(\d+),(\d+)\}", open(keys_file).read())]; found = []
    for i, start in enumerate(starts):
        rng, keys, t = random.Random(start), [], 0
        for n, k in runs:
            keys.append((min(n, start - t), k)); t += keys[-1][0]
            if t >= start: break
        while t < start + length: n, k = 5 << rng.randrange(5), (0, 1, 1, 1, 2, 2, 2, 17, 18, 16, 9, 10, 5, 6, 8, 4)[rng.randrange(16)]; keys.append((n, k)); t += n
        file = out / "wander.h"; file.write_text("= {\n" + "".join(f"{{{n},{k}}},\n" for n, k in keys))
        found += [(*u[:5], ELSEWHERE * (i + 1) + u[5], u[6]) for u in uses_of(out, file, codes) if u[5] * 100 >= start]
    return found


def choose(ready, baker, res, keys, rooms, uses, room):
    """keys: {(segment, shape, place, size)}, rooms: those that are only drawn when a room begins, all at once: that shows;
    uses: {key: {(x, y, size): [(stretch, times)]}}. Gives what is worth its space, the best first, and {key: its lines}, for fill()."""
    X = lambda v: baker.kx[max(-1024, min(v, 2047)) + 1024]; Y = lambda v: baker.ky[max(-1024, min(v, 2047)) + 1024]
    info, load = {}, collections.Counter()
    for key in sorted(keys, key=str):
        seg, shape, place, zoom = key; d = res[seg]
        polygons = list(baker.polygons(d, shape, 0, 0)); slow = sum(ready.slow(d, p, zoom or 64) for p, *_ in polygons)
        lines = record = None; cost = slow
        if zoom is not None:
            lines = baker.bake(d, shape, *(place or (0, 0)), zoom)
            if place: lines = baker.clip(lines)
            if not lines: record = ready.fixed({}, 0)[0]; cost = 100
            else:
                dx, dy = (X(place[0]), Y(place[1])) if place else (0, 0)
                record = ready.runs({y - dy: [(a - dx, b - dx, c) for a, b, c in r] for y, r in lines.items()}, place is None)
                cost = ready.time_of(lines)
        info[key] = lines, record, slow, cost
        for (x, y, size), at in uses.get(key, {}).items():
            for stretch, times in at: load[stretch] += times * (cost if record else slow * max(size, 0) / 64)
    weight = {s: min(max((l / 100 / ready.TICK) ** 2, .03), 8) * (1 if s < ELSEWHERE else ready.ASIDE) for s, l in load.items()}
    items = [] # (saves, bytes, key, what)
    for key, (lines, record, slow, cost) in info.items():
        place = key[2]; worth = lambda at: sum((30 if key in rooms else weight[s]) * n for s, n in at); every = sum(map(worth, uses.get(key, {}).values())) + (2 if place else 15) # and what the playthrough does not show
        if key[3] is None: # exact places
            for (x, y, size), at in uses.get(key, {}).items():
                n = worth(at); big = max(size, 1) / 64; now = cost if record else slow * big; long = len(record) if record else slow / 500 * big
                if n * now > 30000 and -1024 <= x < 2048 and -1024 <= y < 2048 and 0 <= size < 1100: items.append((n * now * .8, long * 1.5, key, ("known", (x, y, size), n, now)))
        if record is None: continue
        first = every * (slow - cost), len(record)
        if place and lines:
            made, quick = ready.fixed(lines, 0); more = every * (cost - quick), len(made) - len(record)
            make = lambda base, l=lines: ready.fixed(l, base)[0]
            if more[0] > 0 and (more[1] <= 0 or more[0] / more[1] >= first[0] / first[1]): items.append((first[0] + more[0], len(made), key, ("place", len(made), make)))
            else:
                items.append((*first, key, ("lines", record)))
                if more[0] > 0: items.append((*more, key, ("place", len(made), make)))
        else:
            items.append((max(first[0], 1), first[1], key, ("lines", record)))
            if not lines or place or len(record) < 40: continue
            lies = collections.Counter()
            for (x, y, _), at in uses.get(key, {}).items():
                if -1024 <= x < 2048 and -1024 <= y < 2048: lies[ready.lie(X(x), Y(y))] += worth(at)
            for (px, py), n in lies.items(): items.append((n * cost * .7, len(record) * 2.5, key, ("tiles", px, py)))
    # what looks best is made and looked at again
    items.sort(key=lambda i: -i[0] / max(i[1], 1)); again, looked = [], 0
    for i in items:
        if i[3][0] == "known":
            if looked > 3.5 * room: continue
            key = i[2]; _, (x, y, size), n, now = i[3]; lines = baker.clip(baker.bake(res[key[0]], key[1], x, y, size))
            if not lines: again.append((n * now, 18, key, ("known", (x, y, size), ("lines", ready.fixed({}, 0)[0])))); continue
            dx, dy = X(x), Y(y); r = ready.runs({l - dy: [(a - dx, b - dx, c) for a, b, c in q] for l, q in lines.items()}); looked += len(r)
            cost = ready.time_of(lines); made, quick = ready.fixed(lines, 0)
            if key[3] is not None: cost = now # it has its lines already
            if cost < now: again.append((n * (now - cost), len(r) + 10, key, ("known", (x, y, size), ("lines", r))))
            if quick < cost: again.append((n * (cost - quick), len(made) + (10 if cost >= now else -len(r)), key, ("known", (x, y, size), ("place", len(made), lambda base, l=lines: ready.fixed(l, base)[0]))))
        elif i[3][0] == "tiles":
            if looked > 2.5 * room: continue
            lines, record, slow, cost = info[i[2]]; _, px, py = i[3]; n = i[0] / cost / .7
            moved = {y + py: [(a + px, b + px, c) for a, b, c in r] for y, r in lines.items()}
            made, quick = ready.fixed(moved, 0, True); looked += len(made)
            if quick < cost: again.append((n * (cost - quick), len(made) + 4, i[2], ("tiles", px, py, len(made), lambda base, l=moved: ready.fixed(l, base, True)[0])))
        else: again.append(i)
    again.sort(key=lambda i: -i[0] / max(i[1], 1))
    return again, {key: i[1] for key, i in info.items()}


def fill(ready, items, record, room):
    """Gives {key: how}, how being ("live",), ("lines", record), ("place", bytes, make) or ("tiles", record, {how it lies: (bytes, make)});
    and {key: {(x, y, size): ("lines", record) or ("place", bytes, make)}}, for exact places of what moves or changes its size."""
    done, known = {k: ["live"] for k in record}, {}
    room -= sum(bytes_of(ready, h) for h in done.values())
    for _, _, key, what in items:
        if what[0] == "known":
            places = known.get(key, {}); old = places.get(what[1])
            if what[2][0] == "lines" and old: continue
            size = bytes_of(ready, what[2]) + 10 - (bytes_of(ready, old) + 10 if old else 0)
            if size <= room: room -= size; known.setdefault(key, {})[what[1]] = what[2]
            continue
        now = done[key]
        if what[0] == "lines" and now[0] != "live": continue
        if what[0] == "tiles":
            new = ["tiles", now[1] if now[0] == "tiles" else record[key], dict(now[2]) if now[0] == "tiles" else {}]; new[2][what[1] | what[2] << 3] = what[3:]
        else: new = list(what)
        size = bytes_of(ready, new) - bytes_of(ready, now)
        if size <= room: room -= size; done[key] = new
    return done, known


def bytes_of(ready, how):
    even = lambda n: n + (n & 1)
    if how[0] == "live": return 18
    if how[0] == "lines": return even(len(how[1]))
    if how[0] == "place": return even(how[1])
    return even(len(how[1])) + ready.TILES + 4 * len(how[2]) + sum(even(size) for size, _ in how[2].values())


class Room:
    """Places in the cartridge that do not cross from one bank to the next."""
    def __init__(self, blob, start, limit, bank):
        self.blob, self.start, at = blob, start, start + len(blob) + (len(blob) & 1); self.free = []
        while at < limit: end = min((at // bank + 1) * bank, limit); self.free.append([at, end]); at = end
    def take(self, size):
        size += size & 1
        for f in self.free:
            if f[1] - f[0] >= size: f[0] += size; return f[0] - size
        raise SystemExit(f"no room for {size} bytes more")
    def left(self): return sum(b - a for a, b in self.free)
    def put(self, at, data):
        n = at - self.start; self.blob.extend(bytes(max(0, n + len(data) - len(self.blob)))); self.blob[n:n + len(data)] = data


def lay(ready, room, done, known, live):
    """Gives {key: address of its record}, and {key: address of the table of its known places}. live(key): the record of one that stays as polygons."""
    want, at = [], {}
    for key, places in known.items():
        want.append((6 + 10 * len(places), key, "known", None))
        for p, how in places.items(): want.append((len(how[1]), key, p, lambda base, r=how[1]: r) if how[0] == "lines" else (how[1], key, p, how[2]))
    for key, how in done.items():
        if how[0] == "live": r = live(key); want.append((len(r), key, 0, lambda base, r=r: r))
        elif how[0] == "lines": want.append((len(how[1]), key, 0, lambda base, r=how[1]: r))
        elif how[0] == "place": want.append((how[1], key, 0, how[2]))
        else:
            want.append((len(how[1]), key, "lines", lambda base, r=how[1]: r)); want.append((ready.TILES + 4 * len(how[2]), key, 0, None))
            want += [(size, key, (lie,), make) for lie, (size, make) in how[2].items()]
    want.sort(key=lambda x: (-x[0], str(x[1:3])))
    need = sum(x[0] + (x[0] & 1) for x in want)
    if need > room.left(): raise SystemExit(f"the shapes take {need - room.left()} bytes too many: {need}")
    for size, key, what, _ in want: at[key, what] = room.take(size)
    for size, key, what, make in want:
        a = at[key, what]
        if what == "known": # those seen most would be first, if anything knew
            data = ready.known({p: ready.BASE + at[key, p] for p in known[key]}, ready.BASE + at[key, 0])
        elif make is None:
            how = done[key]; lies = sorted(how[2])
            data = ready.tiles(how[1], ready.BASE + at[key, "lines"], {l: ready.BASE + at[key, (l,)] for l in lies})
        else: data = make(a % ready.BANK)
        assert len(data) == size, (len(data), size, key, what)
        room.put(a, data)
    return {key: at[key, 0] for key in done}, {key: at[key, "known"] for key in known}
