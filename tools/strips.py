"""Polygons for the original's fill routine.

Our engine fills any outline, row by row, from its leftmost to its rightmost
edge, bottom row included. The original draws a strip: points in pairs, one on
the right and one on the left at the same height, and it leaves the bottom row
out. It also steps down the sides in its own fixed-point way. to_strip() finds
the shortest strip that comes out as exactly the same pixels, at full size.
"""


def _divide(a, b):  # as C does, towards zero
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def rows(polygon):
    """[(left, right)] for each row, as Video::drawQuadStrip fills them."""
    n = polygon[3]
    points = [(polygon[4 + 2 * i], polygon[5 + 2 * i]) for i in range(n)]
    out = []
    for y in range(max(y for _, y in points) + 1):
        lo, hi = 999, -1
        for i in range(n):
            (ax, ay), (bx, by) = points[i], points[(i + 1) % n]
            if ay == by:
                if ay == y:
                    lo, hi = min(lo, ax, bx), max(hi, ax, bx)
            elif min(ay, by) <= y <= max(ay, by):
                x = ax + _divide((y - ay) * (bx - ax), by - ay)
                lo, hi = min(lo, x), max(hi, x)
        out.append((lo, hi))
    return out


def _moves(side, first, slack):
    """For one side: {(from, height): (dx, where it ends up)} for every straight run that fits."""
    out, n = {}, len(side)
    for r in range(n):
        low, high = -1e9, 1e9  # slopes that still pass through every row
        for h in range(1, n - r + 1):
            k = h - 1
            if k:
                base = (side[r + k] - side[r]) * 65536 - first
                low, high = max(low, (base - slack * 65536) / k), min(high, (base + 65535 + slack * 65536) / k)
                if low > high:
                    break
            unit = (0x4000 // h) * 4
            goal = side[r + h] - side[r] if r + h < n else None
            a, b = (-(-low // unit), high // unit) if k else (-255, 255)
            a, b = max(a, -side[r]), min(b, 255 - side[r])  # coordinates are bytes
            if a > b:
                continue
            best = None
            if goal is not None:  # end where the next row starts, if that can be done
                need_low, need_high = -(-(goal * 65536 - first) // (unit * h)), (goal * 65536 + 65535 - first) // (unit * h)
                if max(a, need_low) <= min(b, need_high):
                    best = int(max(a, need_low) + min(b, need_high)) // 2
            if best is None:  # as near the middle as may be
                best = int(a + b) // 2 if k else 0
            out[r, h] = best, side[r] + ((first + h * best * unit) >> 16)
    return out


def _search(spans, slack):
    lefts, rights = [a for a, _ in spans], [b for _, b in spans]
    n = len(spans)
    left, right = _moves(lefts, 0x7FFF, slack), _moves(rights, 0x8000, slack)
    cost, back = [0] + [10 ** 9] * n, [None] * (n + 1)
    for r in range(n):
        for h in range(1, n - r + 1):
            if (r, h) not in left or (r, h) not in right:
                continue
            exact = r + h == n or (left[r, h][1] == lefts[r + h] and right[r, h][1] == rights[r + h])
            if cost[r] + 2 - exact < cost[r + h]:
                cost[r + h], back[r + h] = cost[r] + 2 - exact, r
    steps, r = [], n
    while r:
        steps.append((back[r], r - back[r]))
        r = back[r]
    y, pairs = 0, [(0, lefts[0], rights[0])]
    for r, h in reversed(steps):
        (dl, el), (dr, er) = left[r, h], right[r, h]
        y += h
        pairs.append((y, pairs[-1][1] + dl, pairs[-1][2] + dr))
        if y < n and (el != lefts[y] or er != rights[y]):
            pairs.append((y, pairs[-1][1] + lefts[y] - el, pairs[-1][2] + rights[y] - er))
    return pairs


def fill(polygon):
    """What the original draws for a polygon: [(left, right)] for each row."""
    n = polygon[3]
    p = [(polygon[4 + 2 * i], polygon[5 + 2 * i]) for i in range(n)]
    i, j, out = 0, n - 1, []
    left, right = p[j][0] << 16, p[i][0] << 16
    while i + 1 < j:
        i, j = i + 1, j - 1
        h = (p[j][1] - p[j + 1][1]) & 0xFFFF, (p[i][1] - p[i - 1][1]) & 0xFFFF
        step = [d * (0x4000 // max(1, k)) * 4 for d, k in ((p[j][0] - p[j + 1][0], h[0]), (p[i][0] - p[i - 1][0], h[1]))]
        left, right = left >> 16 << 16 | 0x7FFF, right >> 16 << 16 | 0x8000
        for _ in range(h[1]):
            out.append((left >> 16, right >> 16))
            left, right = left + step[0], right + step[1]
        if h[1] == 0:
            left, right = left + step[0], right + step[1]
    return out


def choices(polygon):
    """[(strip, how many pixels are wrong)], shortest first, each better than the last."""
    if polygon[3] < 3:  # neither engine draws anything
        return [(bytes(polygon), 0)]
    wanted, out = rows(polygon), []
    for slack in (1, .5, .25, 0):
        strip = to_strip(polygon, slack)
        got = fill(strip)
        out.append((strip, sum(abs(a - c) + abs(b - d) for (a, b), (c, d) in zip(got, wanted))))
    best = []
    for strip, wrong in sorted(out, key=lambda c: (len(c[0]), c[1])):
        if not best or wrong < best[-1][1]:
            best.append((strip, wrong))
    return best


def to_strip(polygon, slack=0, most=48):
    """The polygon as a strip. With slack, a side may be that many pixels out."""
    if polygon[3] == 4 and polygon[1] == 0 and polygon[2] <= 1:  # both draw a single point
        return bytes(polygon[:4]) + bytes([0, 0, 0, 1, 0, 1, 0, 0])
    spans = rows(polygon)
    pairs = _search(spans, slack)
    while len(pairs) * 2 > most or any(not 0 <= v <= 255 for pair in pairs for v in pair):
        slack += 1
        if slack > 8:
            raise ValueError(f"this polygon cannot be made into a strip: {polygon.hex()}")
        pairs = _search(spans, slack)
    if len(pairs) == 2 and polygon[1] == 0 and polygon[2] <= 1:  # not a point, though it would pass for one
        pairs.append(pairs[-1])
    out = bytearray(polygon[:3]) + bytes([len(pairs) * 2])
    for y, _, x in pairs:
        out += bytes([x, y])
    for y, x, _ in reversed(pairs):
        out += bytes([x, y])
    return bytes(out)
