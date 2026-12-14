"""Generate the heater-lib carrier boards: an ESP32-C6 board + the green CC1101 868 MHz module.

Variants:
    xiao       Seeed XIAO ESP32C6 (2x7 pins, rows 15.24 mm, Seeed OPL footprint)
    supermini  ESP32-C6 SuperMini (2x10 pins). Row spacing 15.24 mm is ASSUMED: measure before ordering.

Run with KiCad's Python (writes <variant>/heater-carrier.kicad_pcb and <variant>/mockup.png):
    "%LOCALAPPDATA%\\Programs\\KiCad\\10.0\\bin\\python.exe" generate.py xiao
    "%LOCALAPPDATA%\\Programs\\KiCad\\10.0\\bin\\python.exe" generate.py supermini

Board coordinates in mm, y grows downwards, USB-C at the top edge.
Routing rule: horizontal segments on F.Cu, vertical segments on B.Cu, a via at each corner.
No copper pour: keeps the ESP32 and CC1101 antennas clear.
GPIO16/17 (U0TXD/U0RXD, boot log and UART0 console) are kept free: the CC1101 drives GDO0
from power-on, and Arduino's Serial takes GPIO17 back when USB CDC On Boot is off.
CSn (GPIO1) and GDO0 (GPIO2) are the same on both boards.

Two radio slots, usable at the same time (shared SPI bus, one CSn each):
    U2  green CC1101 868 MHz module, 1x8 pins, 2.0 mm pitch (Sauter heaters)
    U3  CC1101 433 MHz module, 2x4 header, 2.54 mm pitch (Somfy RTS, DIO/Chacon)
"""

import os
import sys

import pcbnew
from pcbnew import FromMM, VECTOR2I

HERE = os.path.dirname(os.path.abspath(__file__))

# CC1101 green 868 MHz module pins (module drawing): 1 VCC .. 8 CSN.
# Component side up, body below the pin row: pin 1 is on the right.
CC_PITCH = 2.0
CC_PINS = ["VCC", "GND", "MOSI", "SCK", "MISO", "GDO2", "GDO0", "CSN"]
CC_X = {name: 22.0 - i * CC_PITCH for i, name in enumerate(CC_PINS)}
CC_BODY_W, CC_BODY_H = 17.0, 19.0

# CC1101 433 MHz module with a 2x4 header, 2.54 mm pitch (blue "V2.0" board with SMA, Ebyte E07-M1101D):
# 1 GND, 2 VCC, 3 GDO0, 4 CSN, 5 SCK, 6 MOSI, 7 MISO, 8 GDO2. Pins 1-2 at the top, odd pins on the
# outer column (board edge), even pins on the inner column. The 28 x 15 mm body extends to the right and
# the SMA connector overhangs the right board edge.
# The column order is ASSUMED: check it against the labels on your module (swap CC433_COL_X otherwise).
CC433_PINS = ["GND", "VCC", "GDO0", "CSN", "SCK", "MOSI", "MISO", "GDO2"]
CC433_COL_X = (2.5, 5.04)  # x of the odd pins, x of the even pins
CC433_PITCH = 2.54
CC433_BODY_X, CC433_BODY_H = (0.6, 28.6), 15.0
EDGE_LANE_X = 1.0  # vertical lane along the left board edge

VARIANTS = {
    "xiao": {
        "title": "XIAO ESP32C6",
        "board_h": 68.0,
        "mcu_cy": 11.0,
        "mcu_body": (17.8, 21.0),
        "left": ["D0", "D1", "D2", "D3", "D4", "D5", "D6"],
        "right": ["5V", "GND", "3V3", "D10", "D9", "D8", "D7"],
        "pad": (1.524, 0.889),
        "cc433_y": 36.0,  # centre of the 433 MHz header
        "cc_y": 47.0,
        # net: (mcu pin, cc pin, path kind)
        "nets": {
            "+3V3": ("3V3", "VCC", ("outside", 27.8, 44.0)),
            "GND": ("GND", "GND", ("straight",)),
            "MOSI": ("D10", "MOSI", ("straight",)),   # GPIO18
            "MISO": ("D9", "MISO", ("straight",)),    # GPIO20
            "SCK": ("D8", "SCK", ("straight",)),      # GPIO19
            "CSN": ("D1", "CSN", ("lane", 9.0, 44.5)),   # GPIO1
            "GDO0": ("D2", "GDO0", ("straight",)),    # GPIO2
            "GDO2": ("D5", "GDO2", ("straight",)),    # GPIO23
        },
        # 433 MHz module: net -> mcu pin
        "nets433": {"CSN_433": "D0", "GDO0_433": "D3", "GDO2_433": "D4"},  # GPIO0, GPIO21, GPIO22
        "holes": [(3, 22.5), (26, 22.5), (3, 65), (27, 65)],
        "pin_gpio": {"D0": 0, "D1": 1, "D2": 2, "D3": 21, "D4": 22, "D5": 23, "D6": 16,
                     "D7": 17, "D8": 19, "D9": 20, "D10": 18},
    },
    "supermini": {
        "title": "ESP32-C6 SuperMini",
        "board_h": 71.0,
        "mcu_cy": 13.3,
        "mcu_body": (18.0, 25.6),
        "left": ["16", "17", "0", "1", "2", "3", "4", "5", "6", "7"],
        "right": ["5V", "GND", "3V3", "20", "19", "18", "15", "14", "9", "8"],
        "pad": (1.6, 1.0),
        "cc433_y": 39.0,  # centre of the 433 MHz header
        "cc_y": 50.0,
        "nets": {
            "+3V3": ("3V3", "VCC", ("outside", 27.8, 47.0)),
            "GND": ("GND", "GND", ("straight",)),
            "MOSI": ("18", "MOSI", ("straight",)),
            "MISO": ("20", "MISO", ("straight",)),
            "SCK": ("19", "SCK", ("straight",)),
            "CSN": ("1", "CSN", ("lane", 9.0, 47.5)),
            "GDO0": ("2", "GDO0", ("straight",)),
            "GDO2": ("3", "GDO2", ("straight",)),
        },
        # 433 MHz module: net -> mcu pin
        "nets433": {"CSN_433": "0", "GDO0_433": "6", "GDO2_433": "7"},
        "holes": [(3, 27.5), (26, 27.5), (3, 68), (27, 68)],
        "pin_gpio": {p: int(p) for p in ["16", "17", "0", "1", "2", "3", "4", "5", "6", "7",
                                         "20", "19", "18", "15", "14", "9", "8"]},
    },
}

BOARD_W = 30.0
MCU_CX = 15.0
ROW_HALF = 7.62
PITCH = 2.54
W_SIGNAL, W_POWER = 0.3, 0.5
VIA_D, VIA_DRILL = 0.6, 0.3
POWER_NETS = {"+3V3", "GND"}


def pt(x, y):
    return VECTOR2I(FromMM(x), FromMM(y))


class CarrierBuilder:
    def __init__(self, name):
        self.name = name
        self.v = VARIANTS[name]
        self.out_dir = os.path.join(HERE, name)
        os.makedirs(self.out_dir, exist_ok=True)
        self.board_file = os.path.join(self.out_dir, "heater-carrier.kicad_pcb")
        self.board = pcbnew.BOARD()
        self.board.GetDesignSettings().SetCopperLayerCount(2)
        self.nets = {}
        self.tracks = []  # (layer, x1, y1, x2, y2, width) for the mockup
        for net in list(self.v["nets"]) + list(self.v["nets433"]) + ["5V"]:
            n = pcbnew.NETINFO_ITEM(self.board, net)
            self.board.Add(n)
            self.nets[net] = n

    # --- geometry ---
    def mcu_pos(self, pin):
        n = len(self.v["left"])
        y0 = self.v["mcu_cy"] - (n - 1) / 2 * PITCH
        if pin in self.v["left"]:
            return MCU_CX - ROW_HALF, y0 + self.v["left"].index(pin) * PITCH
        return MCU_CX + ROW_HALF, y0 + self.v["right"].index(pin) * PITCH

    def cc433_pos(self, pin):
        i = CC433_PINS.index(pin)
        return CC433_COL_X[i % 2], self.v["cc433_y"] - 1.5 * CC433_PITCH + (i // 2) * CC433_PITCH

    def net_of_mcu(self, pin):
        for net, (mp, _, _) in self.v["nets"].items():
            if mp == pin:
                return net
        for net, mp in self.v["nets433"].items():
            if mp == pin:
                return net
        return "5V" if pin == "5V" else None

    def net_of_cc433(self, pin):
        shared = {"GND": "GND", "VCC": "+3V3", "SCK": "SCK", "MOSI": "MOSI", "MISO": "MISO"}
        return shared.get(pin) or f"{pin}_433"

    def net_of_cc(self, pin):
        for net, (_, cp, _) in self.v["nets"].items():
            if cp == pin:
                return net
        return None

    # --- primitives ---
    @staticmethod
    def pad_geometry(pad, shape, size, drill):
        try:
            pad.SetShape(pcbnew.F_Cu, shape)
            pad.SetSize(pcbnew.F_Cu, pt(size, size))
        except TypeError:  # pre-padstack API
            pad.SetShape(shape)
            pad.SetSize(pt(size, size))
        pad.SetDrillSize(pt(drill, drill))

    def text(self, s, x, y, size=1.0, angle=0):
        t = pcbnew.PCB_TEXT(self.board)
        t.SetText(s)
        t.SetPosition(pt(x, y))
        t.SetLayer(pcbnew.F_SilkS)
        t.SetTextSize(pt(size, size))
        t.SetTextThickness(FromMM(size * 0.15))
        if angle:
            t.SetTextAngleDegrees(angle)
        self.board.Add(t)

    def line(self, x1, y1, x2, y2, layer, width=0.15, parent=None):
        s = pcbnew.PCB_SHAPE(parent or self.board)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(pt(x1, y1))
        s.SetEnd(pt(x2, y2))
        s.SetLayer(layer)
        s.SetWidth(FromMM(width))
        (parent or self.board).Add(s)

    def rect(self, x1, y1, x2, y2, layer, width=0.15, parent=None):
        self.line(x1, y1, x2, y1, layer, width, parent)
        self.line(x2, y1, x2, y2, layer, width, parent)
        self.line(x2, y2, x1, y2, layer, width, parent)
        self.line(x1, y2, x1, y1, layer, width, parent)

    def footprint(self, ref, value, x, y):
        fp = pcbnew.FOOTPRINT(self.board)
        fp.SetReference(ref)
        fp.SetValue(value)
        fp.SetPosition(pt(x, y))
        self.board.Add(fp)
        fp.Reference().SetVisible(False)
        fp.Value().SetVisible(False)
        return fp

    def th_pad(self, fp, number, x, y, size, drill, square=False, net=None):
        pad = pcbnew.PAD(fp)
        pad.SetAttribute(pcbnew.PAD_ATTRIB_PTH)
        self.pad_geometry(pad, pcbnew.PAD_SHAPE_RECT if square else pcbnew.PAD_SHAPE_CIRCLE, size, drill)
        pad.SetLayerSet(pad.PTHMask())
        pad.SetNumber(number)
        fp.Add(pad)
        pad.SetPosition(pt(x, y))
        if net:
            pad.SetNet(self.nets[net])

    def track(self, net, x1, y1, x2, y2, layer):
        width = W_POWER if net in POWER_NETS else W_SIGNAL
        t = pcbnew.PCB_TRACK(self.board)
        t.SetStart(pt(x1, y1))
        t.SetEnd(pt(x2, y2))
        t.SetLayer(layer)
        t.SetWidth(FromMM(width))
        t.SetNet(self.nets[net])
        self.board.Add(t)
        self.tracks.append((layer, x1, y1, x2, y2, width))

    def via(self, net, x, y):
        v = pcbnew.PCB_VIA(self.board)
        v.SetPosition(pt(x, y))
        v.SetWidth(FromMM(VIA_D))
        v.SetDrill(FromMM(VIA_DRILL))
        v.SetNet(self.nets[net])
        self.board.Add(v)

    def route(self, net, points, start_via=False):
        """start_via: the route starts on a B.Cu track of the same net (a tap), not on a pad."""
        if start_via:
            self.via(net, *points[0])
        layers = []
        for (x1, y1), (x2, y2) in zip(points, points[1:]):
            layer = pcbnew.F_Cu if abs(y1 - y2) < 1e-6 else pcbnew.B_Cu
            self.track(net, x1, y1, x2, y2, layer)
            layers.append(layer)
        for i in range(1, len(points) - 1):
            if layers[i - 1] != layers[i]:
                self.via(net, *points[i])

    # --- build ---
    def build(self):
        v = self.v
        bh = v["board_h"]
        cc_y = v["cc_y"]
        bw, bl = v["mcu_body"]
        cy = v["mcu_cy"]

        mcu = self.footprint("U1", v["title"], MCU_CX, cy)
        size, drill = v["pad"]
        for pin in v["left"] + v["right"]:
            self.th_pad(mcu, pin, *self.mcu_pos(pin), size, drill, net=self.net_of_mcu(pin))
        self.rect(MCU_CX - bw / 2, cy - bl / 2, MCU_CX + bw / 2, cy + bl / 2, pcbnew.F_SilkS, parent=mcu)
        self.rect(MCU_CX - bw / 2 - 0.2, cy - bl / 2 - 0.2, MCU_CX + bw / 2 + 0.2, cy + bl / 2 + 0.2,
                  pcbnew.F_CrtYd, 0.05, parent=mcu)

        cc = self.footprint("U2", "CC1101_868", 15.0, cc_y)
        for i, pin in enumerate(CC_PINS):
            self.th_pad(cc, str(i + 1), CC_X[pin], cc_y, 1.35, 0.8, square=(i == 0), net=self.net_of_cc(pin))
        self.rect(15 - CC_BODY_W / 2, cc_y - 1.2, 15 + CC_BODY_W / 2, cc_y - 1.2 + CC_BODY_H, pcbnew.F_SilkS, parent=cc)
        self.rect(15 - CC_BODY_W / 2 - 0.2, cc_y - 1.4, 15 + CC_BODY_W / 2 + 0.2, cc_y - 1.0 + CC_BODY_H,
                  pcbnew.F_CrtYd, 0.05, parent=cc)

        yc = v["cc433_y"]
        cc433 = self.footprint("U3", "CC1101_433_2x4", 15.0, yc)
        for i, pin in enumerate(CC433_PINS):
            self.th_pad(cc433, str(i + 1), *self.cc433_pos(pin), 1.7, 1.0, square=(i == 0),
                        net=self.net_of_cc433(pin))
        bx1, bx2 = CC433_BODY_X
        self.rect(bx1, yc - CC433_BODY_H / 2, bx2, yc + CC433_BODY_H / 2, pcbnew.F_SilkS, parent=cc433)

        for i, (hx, hy) in enumerate(v["holes"]):
            h = self.footprint(f"H{i + 1}", "M2", hx, hy)
            pad = pcbnew.PAD(h)
            pad.SetAttribute(pcbnew.PAD_ATTRIB_NPTH)
            self.pad_geometry(pad, pcbnew.PAD_SHAPE_CIRCLE, 2.2, 2.2)
            pad.SetLayerSet(pad.UnplatedHoleMask())
            pad.SetNumber("")
            h.Add(pad)
            pad.SetPosition(pt(hx, hy))

        self.rect(0, 0, BOARD_W, bh, pcbnew.Edge_Cuts, 0.1)

        for net, (mpin, cpin, path) in v["nets"].items():
            mx, my = self.mcu_pos(mpin)
            cx = CC_X[cpin]
            if path[0] == "straight":
                self.route(net, [(mx, my), (cx, my), (cx, cc_y)])
            elif path[0] == "outside":
                lane, jog = path[1], path[2]
                self.route(net, [(mx, my), (lane, my), (lane, jog), (cx, jog), (cx, cc_y)])
            elif path[0] == "lane":
                lane, jog = path[1], path[2]
                self.route(net, [(mx, my), (lane, my), (lane, jog), (cx, jog), (cx, cc_y)])

        # 433 MHz slot. Taps on the 868 MHz B.Cu tracks for the shared nets; the paths keep the
        # rule "horizontal on F.Cu, vertical on B.Cu" and run between the header rows.
        P = self.cc433_pos
        r1, r2, r3, r4 = (yc + (k - 1.5) * CC433_PITCH for k in range(4))
        gnd_x = CC_X["GND"]
        self.route("GND", [(gnd_x, yc - 5.3), (P("GND")[0], yc - 5.3), P("GND")], start_via=True)
        self.route("+3V3", [(27.8, yc - 6.3), (P("VCC")[0], yc - 6.3), P("VCC")], start_via=True)
        self.route("MOSI", [(CC_X["MOSI"], r3), P("MOSI")], start_via=True)
        self.route("SCK", [(CC_X["SCK"], yc + 2.54), (EDGE_LANE_X, yc + 2.54), (EDGE_LANE_X, r3), P("SCK")],
                   start_via=True)
        self.route("MISO", [(CC_X["MISO"], yc + 5.5), (P("MISO")[0], yc + 5.5), P("MISO")], start_via=True)
        lanes = {"GDO0_433": EDGE_LANE_X, "CSN_433": 11.0, "GDO2_433": 13.0}
        for net, mpin in v["nets433"].items():
            mx, my = self.mcu_pos(mpin)
            end = P(net[:-4])
            self.route(net, [(mx, my), (lanes[net], my), (lanes[net], end[1]), end])

        for pin in v["left"]:
            x, y = self.mcu_pos(pin)
            self.text(pin, x - 2.6, y, 0.8)
        for pin in v["right"]:
            x, y = self.mcu_pos(pin)
            self.text(pin, x + 2.9, y, 0.8)
        for pin in CC_PINS:
            self.text(pin, CC_X[pin], cc_y + 2.8, 0.8, angle=90)
        self.text("USB-C", MCU_CX, 1.6 if self.name == "xiao" else cy - bl / 2 + 3.6, 0.9)
        self.text(v["title"] if self.name == "xiao" else "C6 SuperMini", MCU_CX, cy + bl / 2 - 1.6 if self.name == "xiao" else cy + 4.5, 0.9)
        self.text("CC1101 868 MHz", 15.0, cc_y + 9.0, 1.0)
        self.text("composants dessus", 15.0, cc_y + 11.0, 0.8)
        self.text("1", CC433_COL_X[0], r1 - 2.6, 0.8)
        legend = ["CC1101 433 MHz", "1 GND   2 VCC", "3 GDO0  4 CSN", "5 SCK   6 MOSI", "7 MISO  8 GDO2"]
        for k, line in enumerate(legend):
            self.text(line, 22.8, yc - 3.8 + k * 1.6, 0.8)
        self.text("SMA >", 25.5, yc + 5.6, 0.8)
        self.text("antenne en bas", 15.0, cc_y + 16.5, 0.8)
        self.text("heater-lib v1", 15.0, bh - 1.5, 0.8)

        self.board.SetFileName(self.board_file)
        pcbnew.SaveBoard(self.board_file, self.board)
        print("saved", self.board_file)

    # --- picture of the finished board (modules mounted) ---
    def mockup(self):
        from PIL import Image, ImageDraw, ImageFont

        v = self.v
        s = 22  # pixels per mm
        margin = 6.0
        ant_len = 9.0
        W = int((BOARD_W + 2 * margin + 6.0) * s)  # room for the 433 MHz SMA past the right edge
        H = int((v["board_h"] + ant_len + 2 * margin) * s)
        img = Image.new("RGB", (W, H), (245, 245, 245))
        d = ImageDraw.Draw(img)

        def P(x, y):
            return ((x + margin) * s, (y + margin) * s)

        def R(x1, y1, x2, y2, **kw):
            d.rounded_rectangle([P(x1, y1), P(x2, y2)], radius=kw.pop("r", 0.4) * s, **kw)

        def font(size_mm, bold=False):
            name = "arialbd.ttf" if bold else "arial.ttf"
            return ImageFont.truetype(os.path.join(os.environ.get("WINDIR", "C:/Windows"), "Fonts", name),
                                      int(size_mm * s))

        def label(txt, x, y, size=0.9, fill=(240, 240, 240), bold=False):
            d.text(P(x, y), txt, fill=fill, font=font(size, bold), anchor="mm")

        # Carrier board
        bh = v["board_h"]
        R(0, 0, BOARD_W, bh, r=1.0, fill=(23, 90, 50), outline=(15, 60, 33), width=3)
        for layer, x1, y1, x2, y2, w in self.tracks:
            if layer == pcbnew.F_Cu:
                d.line([P(x1, y1), P(x2, y2)], fill=(40, 120, 70), width=int(w * s))
        for hx, hy in v["holes"]:
            d.ellipse([P(hx - 1.1, hy - 1.1), P(hx + 1.1, hy + 1.1)], fill=(245, 245, 245), outline=(200, 170, 60), width=4)
        label("heater-lib v1", 15, bh - 1.5, 0.8)

        # ESP32-C6 board
        bw, bl = v["mcu_body"]
        cy = v["mcu_cy"]
        x1, y1, x2, y2 = MCU_CX - bw / 2, cy - bl / 2, MCU_CX + bw / 2, cy + bl / 2
        R(x1, y1, x2, y2, r=0.8, fill=(25, 25, 30), outline=(5, 5, 5), width=3)
        for pin in v["left"] + v["right"]:
            px, py = self.mcu_pos(pin)
            R(px - 0.9, py - 0.75, px + 0.9, py + 0.75, r=0.3, fill=(214, 170, 60))
            d.ellipse([P(px - 0.45, py - 0.45), P(px + 0.45, py + 0.45)], fill=(120, 120, 120))
            used = self.net_of_mcu(pin) in v["nets"]
            tx = px - 2.4 if pin in v["left"] else px + 2.4
            label(pin if not pin.isdigit() else f"{pin}", tx, py, 0.75,
                  fill=(255, 220, 80) if used else (150, 150, 150), bold=used)
        # USB-C, chip, antenna, buttons
        R(MCU_CX - 4.5, y1 - 1.0, MCU_CX + 4.5, y1 + 6.5, r=1.2, fill=(200, 200, 205), outline=(140, 140, 145), width=3)
        R(MCU_CX - 2.8, cy - 1.0, MCU_CX + 2.8, cy + 4.6, r=0.3, fill=(45, 45, 50))
        label("ESP32-C6", MCU_CX, cy + 1.8, 0.7, fill=(200, 200, 200))
        if self.name == "supermini":
            R(MCU_CX + 2.0, y2 - 3.2, MCU_CX + 5.6, y2 - 1.4, r=0.2, fill=(200, 40, 40))
            for bx in (MCU_CX - 3.8, MCU_CX + 3.8):
                R(bx - 1.0, y1 + 7.4, bx + 1.0, y1 + 9.4, r=0.3, fill=(220, 220, 220))
        else:
            R(MCU_CX - 3.5, y2 - 3.6, MCU_CX + 3.5, y2 - 1.6, r=0.2, fill=(230, 230, 230))
        label(v["title"], MCU_CX, cy + 7.2 if self.name == "supermini" else cy + 6.4, 0.8)

        # CC1101 module
        cc_y = v["cc_y"]
        cx1, cy1 = 15 - CC_BODY_W / 2, cc_y - 1.2
        cx2, cy2 = 15 + CC_BODY_W / 2, cy1 + CC_BODY_H
        R(cx1, cy1, cx2, cy2, r=0.5, fill=(30, 140, 70), outline=(15, 90, 40), width=3)
        for pin in CC_PINS:
            px = CC_X[pin]
            R(px - 0.7, cc_y - 0.7, px + 0.7, cc_y + 0.7, r=0.2, fill=(214, 170, 60))
            d.ellipse([P(px - 0.35, cc_y - 0.35), P(px + 0.35, cc_y + 0.35)], fill=(120, 120, 120))
            label(pin, px, cc_y + 2.6, 0.6, fill=(240, 240, 240))
        R(13.0, cc_y + 6.0, 17.0, cc_y + 10.0, r=0.2, fill=(35, 35, 40))
        label("CC1101", 15, cc_y + 8.0, 0.6, fill=(200, 200, 200))
        R(18.5, cc_y + 6.5, 21.5, cc_y + 8.0, r=0.5, fill=(200, 200, 205))
        label("868 MHz", 15, cc_y + 13.0, 0.9)
        # CC1101 433 MHz module (blue board, SMA past the right edge)
        yc = v["cc433_y"]
        bx1, bx2 = CC433_BODY_X
        R(bx1, yc - CC433_BODY_H / 2, bx2, yc + CC433_BODY_H / 2, r=0.5, fill=(30, 80, 170),
          outline=(15, 45, 110), width=3)
        for pin in CC433_PINS:
            px, py = self.cc433_pos(pin)
            R(px - 0.8, py - 0.8, px + 0.8, py + 0.8, r=0.2, fill=(214, 170, 60))
            d.ellipse([P(px - 0.4, py - 0.4), P(px + 0.4, py + 0.4)], fill=(120, 120, 120))
        R(12.0, yc - 2.5, 17.0, yc + 2.5, r=0.2, fill=(35, 35, 40))
        label("CC1101", 14.5, yc, 0.6, fill=(200, 200, 200))
        label("433 MHz", 22.5, yc - 4.5, 0.9)
        R(bx2, yc - 2.0, bx2 + 4.0, yc + 2.0, r=0.2, fill=(214, 170, 60))
        R(bx2 + 4.0, yc - 1.6, bx2 + 11.0, yc + 1.6, r=0.3, fill=(190, 160, 70))
        # Spring antenna past the bottom edge
        ax = 20.5
        d.line([P(ax, cy2 - 1.0), P(ax, cy2 + 0.5)], fill=(184, 115, 51), width=int(0.6 * s))
        yy = cy2 + 0.5
        while yy < cy2 + ant_len:
            d.line([P(ax - 1.3, yy), P(ax + 1.3, yy + 0.5)], fill=(184, 115, 51), width=int(0.45 * s))
            yy += 0.7

        # Wires legend
        legend = [f"{cp} -> {mp}" + (f" (GPIO{v['pin_gpio'][mp]})" if mp in v["pin_gpio"] else "")
                  for net, (mp, cp, _) in v["nets"].items()]
        legend += [f"{net} -> {mp} (GPIO{v['pin_gpio'][mp]})" for net, mp in v["nets433"].items()]
        out = os.path.join(self.out_dir, "mockup.png")
        img.save(out)
        print("saved", out, "|", ", ".join(legend))


if __name__ == "__main__":
    for name in sys.argv[1:] or list(VARIANTS):
        b = CarrierBuilder(name)
        b.build()
        b.mockup()
