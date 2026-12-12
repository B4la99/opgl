#!/usr/bin/env python3
"""Vergleicht zwei PPM-Bilder (von `<beispiel> --shot x.ppm`). Exit 0, wenn die mittlere Abweichung klein ist.
    python tools/compare_ppm.py neu.ppm golden.ppm [max_mittlere_abweichung_0_bis_255, Standard 2.0]"""
import sys


def read(path):
    with open(path, "rb") as f:
        data = f.read()
    parts = data.split(None, 4)
    if parts[0] != b"P6":
        raise SystemExit(f"{path}: kein P6-PPM")
    w, h = int(parts[1]), int(parts[2])
    return w, h, data[-w * h * 3:]


def main():
    a, b = sys.argv[1], sys.argv[2]
    limit = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0
    wa, ha, da = read(a)
    wb, hb, db = read(b)
    if (wa, ha) != (wb, hb):
        raise SystemExit(f"Groesse verschieden: {wa}x{ha} gegen {wb}x{hb}")
    diff = sum(abs(x - y) for x, y in zip(da, db)) / len(da)
    print(f"mittlere Abweichung {diff:.3f} (Grenze {limit})")
    sys.exit(0 if diff <= limit else 1)


if __name__ == "__main__":
    main()
