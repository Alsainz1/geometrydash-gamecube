"""Package the original levels, audio and menu data and convert sprites for GX."""
import argparse
import shutil
import struct
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mkatlas import blit, pack, parse_t3s


def pack_rgb5a3(r, g, b, a):
    if a >= 240:
        return 0x8000 | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)
    return ((a >> 5) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4)


def rgb5a3(image):
    """GX stores these big-endian pixels in 4x4 tiles."""
    width, height = image.size
    pixels = image.load()
    data = bytearray(width * height * 2)
    offset = 0
    for tile_y in range(0, height, 4):
        for tile_x in range(0, width, 4):
            for y in range(tile_y, tile_y + 4):
                for x in range(tile_x, tile_x + 4):
                    r, g, b, a = pixels[x, y]
                    value = pack_rgb5a3(r, g, b, a)
                    struct.pack_into(">H", data, offset, value)
                    offset += 2
    return data


# The big sheets the game keeps loaded during a level. In RGB5A3 they took
# about 14 MB of the GameCube's 24 MB, and the largest levels (Deadlocked)
# then had no room left for their background. As 256-colour (CI8) pages they
# take half that. The glow, gradients and fonts keep their full colours.
CI8_SHEETS = {
    "sprites", "sprites_v2", "robots", "icons", "portals", "ui", "ui_2",
    "grounds", "extras", "bars",
} | {f"bg_one_{n:02d}" for n in range(1, 14)}


def ci8(image):
    """A 256-colour page: its RGB5A3 palette, then 8x4 tiles of indices."""
    width, height = image.size
    # Rounding to RGB5A3 first: pages with 256 colours or fewer stay exact.
    pixels = image.tobytes()
    values = [pack_rgb5a3(*pixels[i:i + 4]) for i in range(0, len(pixels), 4)]
    colours = sorted(set(values))
    if len(colours) <= 256:
        index = {value: i for i, value in enumerate(colours)}
        indices = [index[value] for value in values]
        palette = colours
    else:
        quantized = image.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
        rgba = quantized.getpalette("RGBA")
        palette = [pack_rgb5a3(*rgba[i:i + 4]) for i in range(0, len(rgba), 4)]
        indices = quantized.tobytes()
    palette = (palette + [0] * 256)[:256]
    data = bytearray(512 + width * height)
    struct.pack_into(">256H", data, 0, *palette)
    offset = 512
    for tile_y in range(0, height, 4):
        for tile_x in range(0, width, 8):
            for y in range(tile_y, tile_y + 4):
                row = y * width
                data[offset:offset + 8] = bytes(indices[row + tile_x:row + tile_x + 8])
                offset += 8
    return data


def convert(source, output):
    _, border, files = parse_t3s(source)
    images = [Image.open(path).convert("RGBA") for path in files]

    write_sheet(images, border, output, output.stem in CI8_SHEETS)


def write_sheet(images, border, output, paletted=False):
    placements, sizes = pack(images, border)
    pages = [Image.new("RGBA", (max(w, 4), max(h, 4))) for w, h in sizes]
    for image, (page, x, y, padding) in zip(images, placements):
        blit(pages[page], image, x, y, padding, border)
    with output.open("wb") as target:
        target.write(struct.pack(">4sII", b"GSH1", len(images), len(pages)))
        for page in pages:
            width, height = page.size
            if paletted and width % 8 == 0 and height % 4 == 0:
                target.write(struct.pack(">HHB3x", width, height, 2))
                target.write(ci8(page))
            else:
                target.write(struct.pack(">HHB3x", width, height, 1))
                target.write(rgb5a3(page))
        for image, (page, x, y, _) in zip(images, placements):
            target.write(struct.pack(">6H", page, x, y, *image.size, 0))


def make_v2_sheets(output):
    """The 2.0 objects' and the robots' sheets, sprite by sprite from
    assets/gfx/v2/<sheet>/ (one PNG per sprite, named by its number): their
    order is what source/objects_v2*.inc and the robot code point into."""
    for name in ("sprites_v2", "robots"):
        folder = ROOT / "assets" / "gfx" / "v2" / name
        images = [Image.open(png).convert("RGBA") for png in sorted(folder.glob("*.png"))]
        if not images:
            raise SystemExit(f"{folder} has no sprites: the 2.0 art is missing from assets/gfx/v2/")
        write_sheet(images, "edge", output / f"{name}.psheet", True)


def stage_custom_files(source, destination, extension):
    destination.mkdir(parents=True, exist_ok=True)
    if source is None:
        return
    if not source.is_dir():
        raise ValueError(f"Custom content folder does not exist: {source}")
    for file in source.rglob("*"):
        if not file.is_file() or file.suffix.lower() != extension:
            continue
        relative = file.relative_to(source)
        if not str(relative).isascii():
            raise ValueError(f"GameCube disc paths must use ASCII names: {relative}")
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        if file.resolve() != target.resolve():
            shutil.copy2(file, target)


def build_romfs(romfs):
    for folder in ("main_levels", "menus", "songs", "sfx"):
        shutil.copytree(ROOT / "assets" / "romfs" / folder, romfs / folder)
    for layout in (ROOT / "assets" / "menus").glob("*.txt"):
        shutil.copy2(layout, romfs / "menus" / layout.name)
    # The PS2 (OptiJuegos) 4:3 layouts, kept in assets/menus_ps2/:
    # their main_menu_top_ps2.txt tells the game to use them.
    for layout in (ROOT / "assets" / "menus_ps2").glob("*_ps2.txt"):
        shutil.copy2(layout, romfs / "menus" / layout.name)

    gfx = romfs / "gfx"
    gfx.mkdir()
    for manifest in sorted((ROOT / "assets" / "gfx").rglob("*.t3s")):
        if manifest.stem in {"bg_sheet_01", "bg_sheet_02"}:
            continue
        convert(manifest, gfx / manifest.with_suffix(".psheet").name)
    make_v2_sheets(gfx)


def main(output, external_levels, saved_songs):
    stage_custom_files(external_levels, output / "external_levels", ".gmd")
    stage_custom_files(saved_songs, output / "saved_songs", ".mp3")
    romfs = output / "romfs"

    # Replace the generated tree as a unit so previous builds cannot leak assets.
    with tempfile.TemporaryDirectory(dir=output) as temporary:
        staging = Path(temporary)
        new_romfs = staging / "romfs"
        previous = staging / "previous"
        build_romfs(new_romfs)
        if romfs.exists():
            romfs.rename(previous)
        try:
            new_romfs.rename(romfs)
        except OSError:
            if previous.exists():
                previous.rename(romfs)
            raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--external-levels", type=Path)
    parser.add_argument("--saved-songs", type=Path)
    args = parser.parse_args()
    main(args.output, args.external_levels, args.saved_songs)
