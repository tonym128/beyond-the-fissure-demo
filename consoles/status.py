#!/usr/bin/env python3
"""Writes docs/CONSOLES.md from consoles.json and results/. Nothing on that page is typed in by hand."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIST = json.loads((ROOT / "consoles/consoles.json").read_text())
VERSION = (ROOT / "VERSION").read_text().strip()
YES, NO, DASH = "yes", "**no**", "–"


def result(name):
    f = ROOT / "consoles/results" / f"{name}.json"
    return json.loads(f.read_text()) if f.exists() else {}


def mark(ok): return DASH if ok is None else YES if ok else NO


def video(k):
    p = k.get("play")
    return DASH if not p else NO if "error" in p else DASH if "off" not in p else f"{mark(p['video_ok'])}, {p['off']}% off"


def sound(k, c):
    p = k.get("play")
    if not p or c.get("sound_unknown"): return "not known" if p else DASH
    if "sound" not in p and "error" not in p: return DASH
    return NO if "error" in p else f"{mark(p['sound_ok'])}, {p['sound']}"


def buttons(k):
    i = k.get("input")
    if not i: return DASH
    if "error" in i: return NO
    tests = {a: b for a, b in i.items() if a != "date"}
    bad = [a for a, b in tests.items() if not b]
    return NO + ": " + ", ".join(bad) if bad else f"yes, {len(tests)} of {len(tests)}"


def through(k):
    p = k.get("play")
    return DASH if not p else NO if "error" in p else YES if p["finished"] else f"{NO}: parts {p.get('parts')}"


def main():
    built = {n: c for n, c in LIST.items() if "kind" in c}
    out = [f"""# Consoles

Written by `make consoles-status` from `consoles/consoles.json` and the measurements in `consoles/results/`; do not edit.
The game's version is **{VERSION}** (the file `VERSION`).

    make consoles                        # build them all, into dist/consoles/
    make consoles CONSOLES="ds psp"      # or some
    make test-consoles CONSOLES="ds"     # play them in emulators and note the results

**None of these has been tried on a real console.** Everything here was measured in emulators.

## Builds

| Console | Version | Source | Last built | Size | File | SHA-256 | Engine |
|---|---|---|---|---|---|---|---|"""]
    for n, c in built.items():
        r = result(n)
        port = f"[{c['port']}](https://github.com/{c['engine'].split('github.com')[1].strip(':/').removesuffix('.git')}) at `{c['commit'][:7]}`" if c.get("engine") else c["port"]
        out.append(f"| {c['title']} | {r['version']} | {'`' + r['source'] + '`' if 'source' in r else 'not noted'} | {r['built']} | {r['size'] / 1e6:.1f} MB | `{r['file']}` | `{r['sha256'][:12]}` | {port} |" if r.get("file")
                   else f"| {c['title']} | {DASH} | {DASH} | {DASH} | {DASH} | {DASH} | {DASH} | {port} |")
    out.append("""
**Source** is the commit built from; a + means files that go into the build had changes that were not committed.

## Checks, by emulator

| Console | Emulator | Starts | Picture | Sound | Buttons | Start to finish | Speed |
|---|---|---|---|---|---|---|---|""")
    for n, c in built.items():
        checks = result(n).get("checks", {})
        for emu in list(c.get("emulators", {})) + c.get("own_checks", []) or [None]:
            k = checks.get(emu, {}); b = k.get("boot"); p = k.get("play") or {}
            starts = DASH if not b else NO if "error" in b else mark(b["ok"] or (c.get("sound_unknown") and b["pictures"] >= 10))
            out.append(f"| {c['title']} | {emu or 'not tried'} | {starts} | {video(k)} | {sound(k, c)} | {buttons(k)} | {through(k)} | {str(p['speed']) + '%' if 'speed' in p else DASH} |")
    out.append("""
- **Starts**: the finished file by itself, 40 seconds, with moving pictures (and sound, where that can be heard).
- **Picture**: the recorded run of the whole game, compared with the PC version twice a second. The figure is how much of
  a picture differs on average. At most 3% on average passes, if at most 3% of the
  pictures are more than 6% off (10% on the low-resolution consoles, 12% on the Game Gear and
  Master System; the Master System, with 64 colours, may be 4.5% off on average), and if the hero is missing from at most 5% of any part's.
- **Sound**: how closely the loudness follows the PC version's over the run: 1 is the same, 0.6 passes. Nobody has listened to it.
- **Buttons**: the finished file, with buttons pressed: skip the prologue, right, left, jump, duck.
- **Start to finish**: the recorded run got through all eight parts, prologue to ending, and round to the prologue. It is a
  test build of the same source that reads its keys from the recording instead of the controller.
- **Speed**: against the PC version, loading included.
- **–**: not checked. A new build that differs in any byte loses its checks.

## Notes
""")
    out += [f"- **{c['title']}**: {c['notes']}" for c in built.values() if c.get("notes")]
    out.append("""
## Speed and open issues

A **preview** is not good enough to release.

| Console | State | Speed | Open issues |
|---|---|---|---|""")
    for c, speeds in sorted(((c, [k["play"]["speed"] for k in result(n).get("checks", {}).values() if "speed" in k.get("play", {})]) for n, c in built.items()), key=lambda x: min(x[1], default=999)):
        out.append(f"| {c['title']} | {'**preview**' if c.get('preview') else 'checked' if speeds else 'partly checked' if result(next(n for n, x in built.items() if x is c)).get('checks') else 'never started'} | {f'{min(speeds)}%' if speeds else DASH} | {'<br>'.join(c.get('issues', [])) or DASH} |")
    out.append("\n## Not in this build yet\n\n| Console | State | Port | |\n|---|---|---|---|")
    out += [f"| {c['title']} | {c['state']} | {c['port']} | {c['notes']} |" for c in LIST.values() if "kind" not in c]
    (ROOT / "docs/CONSOLES.md").write_text("\n".join(out) + "\n")


main()
