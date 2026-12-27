"""How far the camera looks ahead in each room: 0, 28 or 56 dots, whichever hides least of what moves, over the recorded run. Looking ahead shows what he
runs into or shoots at; in other rooms what matters comes from behind."""
import collections
import numpy as np
CHOICES = (0, 28, 56)


class Camera:
    """What engine.s does (camera, begin_scene), a step for each picture of the game: 5 sixtieths of a second at 2 ticks."""
    def __init__(self, ahead, x, left): self.a = ahead; self.to = left; self.n = 0; self.lead = -ahead if left else ahead; self.cam = min(max(x - 128 + self.lead, 0), 64)

    def step(self, x, left):
        self.n = 0 if left == self.to else self.n + 5
        if self.n >= 24: self.to = left; self.n = 0
        want = -self.a if self.to else self.a; self.lead += max(-10, min(10, want - self.lead)); at = x - 128 + self.lead
        goal = min(at - 12, 64) if at - 12 > self.cam else max(at + 12, 0) if at + 12 < self.cam else self.cam; self.cam += max(-15, min(15, goal - self.cam)); return self.cam


def choose(R, keys, rooms, parent):
    """rooms: (part, still); parent: the room that others are a variant of. Gives the choice for each."""
    s, _ = R.run(keys); hidden = collections.defaultdict(lambda: np.zeros(len(CHOICES))); prev = None; cams = None; small = lambda n, back=None: R.draw(R.items(n), 80, 50, s=64, back=back)
    for r in s:
        k = int(r["part"]), int(r["still"])
        if k not in rooms: prev = None; continue
        x, left, k = int(r["var"][0]), r["var"][4] == 1, parent.get(k, k); a = small(r["list"], small(r["back"]))
        if prev is None or prev[0] != k: cams = [Camera(c, x, left) for c in CHOICES]
        else:
            moved = (a != prev[1]).sum(0)
            for i, c in enumerate(cams): at = round(c.step(x, left) / 4); hidden[k][i] += min(moved[:at].sum() + moved[at + 64:].sum(), 60)       # a flash of light all over counts, but not for everything
        prev = k, a
    out = {}
    for k in rooms:
        h = hidden[parent.get(k, k)]; i = int(h.argmin()); out[k] = CHOICES[i] if h[i] < .85 * h[0] - 20 else 0       # a camera that stays with him is calmer
    return out, hidden
