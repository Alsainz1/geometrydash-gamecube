"""Check that the PS2 layouts only use sprites the built sheets have.

    python tools/check_ps2_layouts.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mkatlas import parse_t3s  # noqa: E402

# source/menus/core/ui_screen.c's sheet numbers
SHEETS = {0: "ui", 1: "ui_2", 2: "windows", 3: "sprites", 4: "portals", 6: "grounds",
          7: "icons", 9: "bars", 10: "extras"}


def main():
    counts = {}
    for number, name in SHEETS.items():
        manifest = next((ROOT / "assets" / "gfx").rglob(f"{name}.t3s"), None)
        if manifest:
            counts[number] = len(parse_t3s(manifest)[2])
    bad = 0
    for layout in sorted((ROOT / "assets" / "menus_ps2").glob("*.txt")):
        for n, line in enumerate(layout.read_text(encoding="utf-8").splitlines(), 1):
            if line.lstrip().startswith("#"):
                continue
            ident = re.search(r"\bid=(\d+)", line)
            if not ident:
                continue
            sheet = int(re.search(r"\bsheet=(\d+)", line).group(1)) if re.search(r"\bsheet=(\d+)", line) else 0
            if sheet in counts and int(ident.group(1)) >= counts[sheet]:
                bad += 1
                print(f"{layout.name}:{n}: id {ident.group(1)} on sheet {sheet} ({SHEETS[sheet]}, "
                      f"{counts[sheet]} sprites): {line.strip()}")
    print("all sprites present" if not bad else f"{bad} missing sprites")


if __name__ == "__main__":
    main()
