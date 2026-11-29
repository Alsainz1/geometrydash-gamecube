"""Build a GameCube disc image containing the native DOL and its ROM assets."""
import shutil
import struct
import sys
from pathlib import Path

ALIGN = 32
APPLOADER_OFFSET = 0x2440


def aligned(number, alignment=ALIGN):
    return (number + alignment - 1) & -alignment


def filesystem(root):
    entries = []
    names = bytearray()

    def add(path, parent, is_root=False):
        index = len(entries)
        name = len(names)
        names.extend(("" if is_root else path.name).encode("ascii") + b"\0")
        entries.append([name, 0, 0, path])
        if path.is_dir():
            for child in sorted(path.iterdir(), key=lambda child: child.name.lower()):
                add(child, index)
            entries[index][:3] = (0x01000000 | name, parent, len(entries))
        else:
            entries[index][2] = path.stat().st_size

    # The disc root contains a gdgc directory, matching the SD layout.
    entries.append([0x01000000, 0, 0, None])
    names.append(0)
    add(root, 0)
    entries[0][2] = len(entries)
    return entries, names


def build(output, dol, apploader, assets):
    dol = dol.read_bytes()
    app = apploader.read_bytes()
    app_header = struct.pack(">16sIIII", b"2026/11/07", 0x81200000, len(app), 0, 0)
    dol_offset = aligned(APPLOADER_OFFSET + len(app_header) + len(app))
    fst_offset = aligned(dol_offset + len(dol))

    entries, names = filesystem(assets)
    fst_size = aligned(len(entries) * 12 + len(names))
    if fst_size > 0x10000:
        raise ValueError("Disc filesystem table exceeds reserved memory")
    cursor = aligned(fst_offset + fst_size, 0x2000)
    for entry in entries:
        if not entry[0] >> 24:
            entry[1] = cursor
            cursor = aligned(cursor + entry[2])

    header = bytearray(APPLOADER_OFFSET)
    header[:6] = b"GDHE01"
    struct.pack_into(">I", header, 0x1C, 0xC2339F3D)
    title = b"Geometry Dash GameCube"
    header[0x20:0x20 + len(title)] = title
    struct.pack_into(">4I", header, 0x420, dol_offset, fst_offset, fst_size, fst_size)
    struct.pack_into(">I", header, 0x458, 1)  # NTSC-U

    with output.open("wb") as image:
        image.write(header)
        image.write(app_header)
        image.write(app)
        image.seek(dol_offset)
        image.write(dol)
        image.seek(fst_offset)
        for name, position, size, _ in entries:
            image.write(struct.pack(">3I", name, position, size))
        image.write(names)
        for name, position, _, path in entries:
            if not name >> 24:
                image.seek(position)
                with path.open("rb") as source:
                    shutil.copyfileobj(source, image)
        image.truncate(aligned(cursor, 0x8000))


if __name__ == "__main__":
    build(*map(Path, sys.argv[1:]))
