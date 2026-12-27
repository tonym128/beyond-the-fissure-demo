#!/usr/bin/env python3
"""Pack dist/chgame/BeyondTheFissure.chgame: the program for both boards, and BTF.DAT for the card.

Run tests/chgame/run.sh and chgame/build.sh first.
"""
import datetime
import json
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DIST = ROOT / "dist/chgame"
ID, TITLE, VERSION, AUTHOR = "beyond_the_fissure", "BEYOND THE FISSURE", "1.0", "Tony Mamacos"
TEXT = ("A cinematic platformer in the manner of Another World, on that game's own virtual machine: from the prologue "
        "through six stages to the ending. The stage you reached is saved. Needs BTF.DAT on the card, where the cart puts it.")
BUTTONS = [("LEFT/RIGHT", "Move"), ("UP or B", "Jump, climb"), ("DOWN", "Duck"), ("A", "Action, skip the prologue, go on after a death"),
           ("SELECT", "Start the stage again"), ("START", "Hold 3 s to exit")]


def image(board):
    data = (DIST / board / "BeyondTheFissure.ino.bin").read_bytes()
    return data + b"\xff" * (-len(data) % 4)


game = {"id": ID, "title": TITLE, "version": VERSION, "author": AUTHOR, "description": TEXT, "genre": "Adventure",
        "buttons": [{"control": c, "action": a} for c, a in BUTTONS],
        "binaries": [{"device": b, "filename": f"{ID}/{b}.bin"} for b in ("rev0", "rev1")],
        "sdcard": f"{ID}/sdcard/", "cartImage": f"{ID}/cover.png"}
info = {"schemaVersion": 1, "title": TITLE, "version": VERSION, "author": AUTHOR, "description": TEXT, "genre": "Adventure",
        "date": datetime.date.today().isoformat(), "launch": ID, "games": [game], "menu": {"cover": f"{ID}/cover.png"}}
out = DIST / "BeyondTheFissure.chgame"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("info.json", json.dumps(info, indent=2))
    for b in ("rev0", "rev1"):
        z.writestr(f"{ID}/{b}.bin", image(b))
    z.write(DIST / "card/BTF.DAT", f"{ID}/sdcard/BTF.DAT")
    z.write(ROOT / "chgame/cover.png", f"{ID}/cover.png")
print(f"{out}: {out.stat().st_size / 1024:.0f} KB")
