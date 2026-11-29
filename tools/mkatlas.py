"""
Sprite atlas helpers for tools/build_assets.py.

The game picks its sprites by their position in a .t3s list (the image list
of the original art), so the order is kept. parse_t3s reads a list, pack
places the images on pages of at most 512x512, and blit copies one image onto
its page with the border the list asked for.
"""
import os

PAGE_MAX = 512


def parse_t3s(path):
    lines = [l.strip() for l in open(path) if l.strip()]
    opts = lines[0].split()
    fmt = opts[opts.index('-f') + 1] if '-f' in opts else 'rgba8888'
    border = opts[opts.index('--border') + 1] if '--border' in opts else 'none'
    base = os.path.dirname(path)
    return fmt, border, [os.path.join(base, l) for l in lines[1:]]


def pow2(n):
    p = 16  # a swizzled T8 page is at least one 16 byte block wide
    while p < n:
        p *= 2
    return p


def pack(images, border):
    """Shelf packer: tallest first. Returns per image (page, x, y) and page sizes."""
    pad = 1 if border != 'none' else 0
    order = sorted(range(len(images)), key=lambda i: (-images[i].size[1], -images[i].size[0]))
    pages = []          # [shelves, used_h] ; shelf = [y, h, x_cursor]
    place = [None] * len(images)

    for i in order:
        w, h = images[i].size
        p = pad if w + 2 * pad <= PAGE_MAX and h + 2 * pad <= PAGE_MAX else 0
        bw, bh = w + 2 * p, h + 2 * p
        done = False
        for pi, page in enumerate(pages):
            shelves = page[0]
            for shelf in shelves:
                if bh <= shelf[1] and shelf[2] + bw <= PAGE_MAX:
                    place[i] = (pi, shelf[2] + p, shelf[0] + p, p)
                    shelf[2] += bw
                    done = True
                    break
            if done:
                break
            if page[1] + bh <= PAGE_MAX:
                shelves.append([page[1], bh, bw])
                place[i] = (pi, p, page[1] + p, p)
                page[1] += bh
                done = True
                break
        if not done:
            pages.append([[[0, bh, bw]], bh])
            place[i] = (len(pages) - 1, p, p, p)

    sizes = []
    for pi, page in enumerate(pages):
        mw = max(s[2] for s in page[0])
        sizes.append((pow2(mw), pow2(page[1])))
    return place, sizes


def blit(canvas, img, x, y, p, border):
    canvas.paste(img, (x, y))
    if p == 0 or border != 'edge':
        return
    w, h = img.size
    # extend the edge pixels into the border, so linear filtering doesn't
    # pull in the neighbour's texels (tex3ds --border edge)
    canvas.paste(img.crop((0, 0, w, 1)), (x, y - 1))
    canvas.paste(img.crop((0, h - 1, w, h)), (x, y + h))
    canvas.paste(img.crop((0, 0, 1, h)), (x - 1, y))
    canvas.paste(img.crop((w - 1, 0, w, h)), (x + w, y))
    for cx, cy, sx, sy in ((x - 1, y - 1, 0, 0), (x + w, y - 1, w - 1, 0),
                           (x - 1, y + h, 0, h - 1), (x + w, y + h, w - 1, h - 1)):
        canvas.putpixel((cx, cy), img.getpixel((sx, sy)))
