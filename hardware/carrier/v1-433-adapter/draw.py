"""Draw the v1 433 MHz adapter: a perfboard piece that plugs into the v1 2x4 slot and takes the
TI-CC1101 2x5 module. Writes top.png (component side) and bottom.png (solder side, mirrored).

    python draw.py
"""

import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))

COLS, ROWS = 5, 4
# (row, col) on the perfboard seen from the top, row 0 towards the ESP32 / USB-C.
# Module socket (female 2x5, top side): rows 0-1, module pin number and name.
MODULE = {
    (0, 0): (9, "GND"), (0, 1): (7, "CSN"), (0, 2): (5, "SO"), (0, 3): (3, "SI"), (0, 4): (1, "VCC"),
    (1, 0): (10, "GND"), (1, 1): (8, "GDO0"), (1, 2): (6, "GDO2"), (1, 3): (4, "SCK"), (1, 4): (2, "VCC"),
}
# Carrier pins (male 2x4, bottom side, into the v1 slot): rows 2-3, v1 pad number and signal.
CARRIER = {
    (2, 0): (7, "MISO"), (2, 1): (5, "SCK"), (2, 2): (3, "GDO0"), (2, 3): (1, "GND"),
    (3, 0): (8, "GDO2"), (3, 1): (6, "MOSI"), (3, 2): (4, "CSN"), (3, 3): (2, "VCC"),
}
# Wires on the solder side: (carrier hole, module hole, colour)
WIRES = [
    ((2, 3), (0, 0), "GND", (40, 40, 40)),
    ((3, 3), (1, 4), "VCC", (220, 30, 30)),
    ((2, 0), (0, 2), "MISO / SO", (30, 120, 220)),
    ((3, 1), (0, 3), "MOSI / SI", (0, 160, 160)),
    ((2, 1), (1, 3), "SCK", (230, 150, 0)),
    ((3, 2), (0, 1), "CSN", (150, 60, 200)),
    ((2, 2), (1, 1), "GDO0", (30, 160, 60)),
    ((3, 0), (1, 2), "GDO2", (200, 90, 160)),
]
BRIDGES = [((0, 0), (1, 0), "GND"), ((0, 4), (1, 4), "VCC")]  # solder bridge between neighbour holes

S = 150  # pixels per 2.54 mm hole pitch
MARGIN_X, MARGIN_TOP, MARGIN_BOTTOM = 230, 290, 430


def font(size, bold=False):
    name = "arialbd.ttf" if bold else "arial.ttf"
    return ImageFont.truetype(os.path.join(os.environ.get("WINDIR", "C:/Windows"), "Fonts", name), size)


def draw(mirror):
    W = MARGIN_X * 2 + (COLS - 1) * S
    H = MARGIN_TOP + MARGIN_BOTTOM + (ROWS - 1) * S
    img = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(img)

    def xy(rc):
        r, c = rc
        if mirror:
            c = COLS - 1 - c
        return MARGIN_X + c * S, MARGIN_TOP + r * S

    # Perfboard
    x0, y0 = xy((0, 0))
    x1, y1 = xy((ROWS - 1, COLS - 1))
    bx0, bx1 = min(x0, x1) - S * 0.6, max(x0, x1) + S * 0.6
    d.rounded_rectangle([bx0, y0 - S * 0.6, bx1, y1 + S * 0.6], 12, fill=(196, 160, 100), outline=(120, 90, 40), width=3)
    title = "SOLDER SIDE (bottom view, flipped left-right)" if mirror else "COMPONENT SIDE (top view)"
    d.text((W / 2, 40), title, fill="black", font=font(40, True), anchor="mm")
    d.text((W / 2, 95), "ESP32 / USB-C this way", fill=(90, 90, 90), font=font(30), anchor="mm")
    d.polygon([(W / 2 - 22, 150), (W / 2 + 22, 150), (W / 2, 122)], fill=(90, 90, 90))
    d.line([(W / 2, 150), (W / 2, 185)], fill=(90, 90, 90), width=6)

    # Outlines of the two headers
    def outline(rows, cols, colour, label, above):
        a = xy((rows[0], cols[0]))
        b = xy((rows[1], cols[1]))
        xa, xb = sorted([a[0], b[0]])
        d.rectangle([xa - S * 0.48, a[1] - S * 0.48, xb + S * 0.48, b[1] + S * 0.48], outline=colour, width=6)
        ly = a[1] - S * 0.62 if above else b[1] + S * 0.62
        d.text(((xa + xb) / 2, ly), label, fill=colour, font=font(26, True), anchor="mm")

    if not mirror:
        outline((0, 1), (0, 4), (20, 20, 20), "female 2x5 socket: TI-CC1101 module (top side)", True)
        outline((2, 3), (0, 3), (110, 110, 110), "male 2x4 pins, under the board (into the v1 slot)", False)
    else:
        outline((0, 1), (0, 4), (20, 20, 20), "module socket pins", True)
        outline((2, 3), (0, 3), (110, 110, 110), "male 2x4 pins: plug side", False)

    # Wires and bridges (solder side only)
    if mirror:
        for a, b, name in BRIDGES:
            d.line([xy(a), xy(b)], fill=(60, 60, 60) if name == "GND" else (220, 30, 30), width=26)
        for k, (a, b, name, colour) in enumerate(WIRES):
            (xa, ya), (xb, yb) = xy(a), xy(b)
            # route: out of the carrier hole sideways, then to the module hole, with a small offset per wire
            off = (k - 3.5) * 7
            mid = ((xa + xb) / 2 + off, (ya + yb) / 2 + off)
            d.line([(xa, ya), mid, (xb, yb)], fill=colour, width=9, joint="curve")

    # Holes
    for r in range(ROWS):
        for c in range(COLS):
            x, y = xy((r, c))
            used = (r, c) in MODULE or (r, c) in CARRIER
            d.ellipse([x - 26, y - 26, x + 26, y + 26], fill=(230, 190, 90) if used else (215, 185, 130),
                      outline=(150, 110, 40), width=3)
            d.ellipse([x - 10, y - 10, x + 10, y + 10], fill=(60, 50, 40))
            if (r, c) in MODULE:
                n, name = MODULE[(r, c)]
                d.text((x, y - 40), f"{n} {name}", fill="black", font=font(24, True), anchor="mm")
            if (r, c) in CARRIER:
                n, name = CARRIER[(r, c)]
                d.text((x, y + 40), f"v1 {n} {name}", fill=(90, 90, 90), font=font(22, True), anchor="mm")

    # Wire list
    y = H - MARGIN_BOTTOM + 150
    d.text((40, y), "Wires (solder side):  v1 pad  ->  module pin", fill="black", font=font(28, True))
    for k, (a, b, name, colour) in enumerate(WIRES):
        n1, s1 = CARRIER[a]
        n2, s2 = MODULE[b]
        yy = y + 40 + (k % 4) * 36
        xx = 40 + (k // 4) * (W // 2)
        d.rectangle([xx, yy + 6, xx + 30, yy + 24], fill=colour)
        d.text((xx + 42, yy), f"v1 {n1} {s1}  ->  {n2} {s2}", fill="black", font=font(24))
    d.text((40, y + 200), "Solder bridges: module 9-10 (GND), module 1-2 (VCC)", fill="black", font=font(24))

    out = os.path.join(HERE, "bottom.png" if mirror else "top.png")
    img.save(out)
    print("saved", out)


if __name__ == "__main__":
    draw(False)
    draw(True)
