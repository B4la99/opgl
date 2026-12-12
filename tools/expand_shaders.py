#!/usr/bin/env python3
"""Loest #include in allen Shadern auf und schreibt sie nach <ausgabe>/<name>.vert|.frag.
Danach kann man sie mit glslangValidator pruefen:
    python tools/expand_shaders.py build/shaders_expanded
    glslangValidator build/shaders_expanded/*.vert build/shaders_expanded/*.frag
Packs werden nicht beruecksichtigt, nur assets/base/shaders."""
import pathlib
import re
import sys

SRC = pathlib.Path(__file__).resolve().parent.parent / "assets" / "base" / "shaders"
INC = re.compile(r'^\s*#include\s+"([^"]+)"\s*$')


def expand(name, stack=()):
    if name in stack or len(stack) >= 8:
        raise RuntimeError(f"#include-Kreis oder zu tief: {' -> '.join(stack + (name,))}")
    out = []
    for line in (SRC / name).read_text(encoding="utf-8").splitlines():
        m = INC.match(line)
        out.append(expand(m.group(1), stack + (name,)) if m else line)
    return "\n".join(out)


def main():
    dst = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "build/shaders_expanded")
    dst.mkdir(parents=True, exist_ok=True)
    count = 0
    for f in sorted(SRC.iterdir()):
        if f.suffix in (".vert", ".frag"):
            (dst / f.name).write_text(expand(f.name) + "\n", encoding="utf-8")
            count += 1
    print(f"{count} Shader nach {dst} geschrieben")


if __name__ == "__main__":
    main()
