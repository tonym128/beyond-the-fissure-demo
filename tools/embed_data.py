#!/usr/bin/env python3
"""Turn data/ into one C++ source file, for builds that carry their own data.

usage: embed_data.py DATA_DIR OUT.cpp
"""
import sys
from pathlib import Path


def main():
    data_dir, out = Path(sys.argv[1]), Path(sys.argv[2])
    files = [data_dir / "memlist.bin"] + sorted(data_dir.glob("bank*"))
    if not files[0].exists() or len(files) < 2:
        sys.exit(f"no game data in {data_dir}")

    parts = ['#include "hal/embedded_data.h"\n']
    for i, f in enumerate(files):
        raw = f.read_bytes()
        rows = (",".join(map(str, raw[o:o + 64])) for o in range(0, len(raw), 64))
        parts.append(f"static const uint8_t file{i}[] = {{\n" + ",\n".join(rows) + "};\n")
    parts.append("const EmbeddedFile kEmbeddedFiles[] = {\n")
    parts += [f'    {{"{f.name}", file{i}, sizeof(file{i})}},\n' for i, f in enumerate(files)]
    parts.append("};\n")
    parts.append(f"const size_t kEmbeddedFileCount = {len(files)};\n")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("".join(parts))


main()
