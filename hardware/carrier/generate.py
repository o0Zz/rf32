"""Generate the rf32 carrier board: ESP32-C6 SuperMini + CC1101 868 MHz + CC1101 433 MHz.

Run with KiCad's Python (writes supermini/heater-carrier.kicad_pcb and supermini/mockup.png):
    "%LOCALAPPDATA%\\Programs\\KiCad\\10.0\\bin\\python.exe" generate.py

Board coordinates in mm, y grows downwards, USB-C at the top edge.
Routing rule: horizontal segments on F.Cu, vertical segments on B.Cu, a via at each corner.
No copper pour: keeps the ESP32 and CC1101 antennas clear.

Two radio slots side by side under the ESP32-C6 board, antennas past the bottom edge:
    U3 (left)   CC1101 433 MHz module, 2x5 header, 2.54 mm pitch (Somfy RTS, DIO/Chacon)
    U2 (right)  green CC1101 868 MHz module, 1x8 pins, 2.0 mm pitch (Sauter heaters)
Fit one or both: they share SCK/MOSI/MISO and each has its own CSn. MISO can be shared because a
CC1101 puts SO in high impedance while its CSn is high (IOCFG1 default).

GPIO16/17 (U0TXD/U0RXD, boot log and UART0 console) are kept free: a CC1101 drives GDO0 from
power-on, and Arduino's Serial takes GPIO17 back when USB CDC On Boot is off.
"""

import os

import pcbnew
from pcbnew import FromMM, VECTOR2I

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.join(HERE, "supermini")

BOARD_W, BOARD_H = 36.0, 61.5  # fits a 66 x 36.6 mm box
HOLES = [(2.5, 2.5), (33.5, 2.5)]
W_SIGNAL, W_POWER = 0.3, 0.5
VIA_D, VIA_DRILL = 0.6, 0.3
POWER_NETS = {"+3V3", "GND"}

# ESP32-C6 SuperMini, top view, USB-C at the top. Row spacing 15.24 mm is ASSUMED: measure your board.
MCU_CX, MCU_CY = 18.0, 13.3
MCU_BODY_W, MCU_BODY_H = 18.0, 25.6
ROW_HALF = 7.62
PITCH = 2.54
MCU_PAD = (1.6, 1.0)
MCU_LEFT = ["16", "17", "0", "1", "2", "3", "4", "5", "6", "7"]
MCU_RIGHT = ["5V", "GND", "3V3", "20", "19", "18", "15", "14", "9", "8"]

# Green CC1101 868 MHz module (module drawing): 1 VCC .. 8 CSN, component side up, body below the
# pin row, pin 1 on the right. Body 17 x 19 mm, spring antenna past the bottom board edge.
CC_PINS = ["VCC", "GND", "MOSI", "SCK", "MISO", "GDO2", "GDO0", "CSN"]
CC_CX = BOARD_W - 0.5 - 17.0 / 2  # 0.5 mm from the right edge
CC_X = {name: CC_CX + 7.0 - i * 2.0 for i, name in enumerate(CC_PINS)}
CC_BODY_W, CC_BODY_H = 17.0, 19.0  # 17 mm measured
CC_Y = BOARD_H - CC_BODY_H + 1.2  # pin row; the module body ends at the bottom edge

# Blue "TI-CC1101" 433 MHz module with SMA, 32 x 17.3 mm (measured), 2x5 header centred on a short
# edge. Labels on the module (photo of the user's module), component side up, header at the top:
#   edge row   (top):    GND  CSN   SO    SI   VCC      odd pins 9 7 5 3 1
#   inner row  (bottom): GND  GDO0  GDO2  SCK  VCC      even pins 10 8 6 4 2
# Pin 1 (VCC, square pad) top right. SMA past the bottom board edge.
CC433_PINS = ["VCC", "VCC", "SI", "SCK", "SO", "GDO2", "CSN", "GDO0", "GND", "GND"]  # pins 1 to 10
CC433_CX = 9.0  # module 0.35 mm from the left edge, 0.85 mm gap to the 868 MHz module
CC433_Y = 31.5  # edge (top) row
CC433_BODY_W, CC433_BODY_H = 17.3, 32.0
CC433_TOP = CC433_Y - 2.0  # module edge above the header

# net: MCU pin. The 868 MHz module uses the first group, the 433 MHz module the second.
NETS_MCU = {
    "+3V3": "3V3", "GND": "GND", "MOSI": "18", "SCK": "19", "MISO": "20",
    "CSN": "1", "GDO0": "2", "GDO2": "3",
    "CSN_433": "0", "GDO0_433": "6", "GDO2_433": "7",
}


def pt(x, y):
    return VECTOR2I(FromMM(x), FromMM(y))


def mcu_pos(pin):
    y0 = MCU_CY - (len(MCU_LEFT) - 1) / 2 * PITCH
    if pin in MCU_LEFT:
        return MCU_CX - ROW_HALF, y0 + MCU_LEFT.index(pin) * PITCH
    return MCU_CX + ROW_HALF, y0 + MCU_RIGHT.index(pin) * PITCH


def cc433_pos(i):
    """Pin i + 1: odd pins on the top row, pin 1 on the right."""
    return CC433_CX + 2 * PITCH - (i // 2) * PITCH, CC433_Y + (i % 2) * PITCH


def cc433_pin(name, row):
    """Position of the pin called name on row 0 (top, odd pins) or 1 (bottom, even pins)."""
    return next(cc433_pos(i) for i, n in enumerate(CC433_PINS) if n == name and i % 2 == row)


def net_of_mcu(pin):
    if pin == "5V":
        return "5V"
    return next((net for net, mp in NETS_MCU.items() if mp == pin), None)


def net_of_cc(pin):
    return {"VCC": "+3V3"}.get(pin, pin)


def net_of_cc433(pin):
    shared = {"GND": "GND", "VCC": "+3V3", "SCK": "SCK", "SI": "MOSI", "SO": "MISO"}
    return shared.get(pin) or f"{pin}_433"


class CarrierBuilder:
    def __init__(self):
        os.makedirs(OUT_DIR, exist_ok=True)
        self.board_file = os.path.join(OUT_DIR, "heater-carrier.kicad_pcb")
        self.board = pcbnew.BOARD()
        self.board.GetDesignSettings().SetCopperLayerCount(2)
        self.nets = {}
        self.tracks = []  # (layer, x1, y1, x2, y2, width) for the mockup
        for net in list(NETS_MCU) + ["5V"]:
            n = pcbnew.NETINFO_ITEM(self.board, net)
            self.board.Add(n)
            self.nets[net] = n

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

    def text(self, s, x, y, size=0.8, angle=0):
        t = pcbnew.PCB_TEXT(self.board)
        t.SetText(s)
        t.SetPosition(pt(x, y))
        t.SetLayer(pcbnew.F_SilkS)
        t.SetTextSize(pt(size, size))
        t.SetTextThickness(FromMM(max(0.16, size * 0.15)))  # JLCPCB minimum silkscreen stroke is 0.153 mm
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
        mcu = self.footprint("U1", "ESP32-C6 SuperMini", MCU_CX, MCU_CY)
        for pin in MCU_LEFT + MCU_RIGHT:
            self.th_pad(mcu, pin, *mcu_pos(pin), *MCU_PAD, net=net_of_mcu(pin))
        x1, y1 = MCU_CX - MCU_BODY_W / 2, MCU_CY - MCU_BODY_H / 2
        x2, y2 = MCU_CX + MCU_BODY_W / 2, MCU_CY + MCU_BODY_H / 2
        self.rect(x1, y1, x2, y2, pcbnew.F_SilkS, parent=mcu)
        self.rect(x1 - 0.2, y1 - 0.2, x2 + 0.2, y2 + 0.2, pcbnew.F_CrtYd, 0.05, parent=mcu)

        bottom = BOARD_H - 0.3  # module outlines stop short of the board edge
        cc = self.footprint("U2", "CC1101_868", CC_CX, CC_Y)
        for i, pin in enumerate(CC_PINS):
            self.th_pad(cc, str(i + 1), CC_X[pin], CC_Y, 1.35, 0.8, square=(i == 0), net=net_of_cc(pin))
        self.rect(CC_CX - CC_BODY_W / 2, CC_Y - 1.2, CC_CX + CC_BODY_W / 2, bottom, pcbnew.F_SilkS, parent=cc)

        cc433 = self.footprint("U3", "CC1101_433_2x5", CC433_CX, CC433_Y + PITCH / 2)
        for i, pin in enumerate(CC433_PINS):
            self.th_pad(cc433, str(i + 1), *cc433_pos(i), 1.7, 1.0, square=(i == 0), net=net_of_cc433(pin))
        self.rect(CC433_CX - CC433_BODY_W / 2, CC433_TOP, CC433_CX + CC433_BODY_W / 2, bottom,
                  pcbnew.F_SilkS, parent=cc433)

        for i, (hx, hy) in enumerate(HOLES):
            h = self.footprint(f"H{i + 1}", "M2", hx, hy)
            pad = pcbnew.PAD(h)
            pad.SetAttribute(pcbnew.PAD_ATTRIB_NPTH)
            self.pad_geometry(pad, pcbnew.PAD_SHAPE_CIRCLE, 2.2, 2.2)
            pad.SetLayerSet(pad.UnplatedHoleMask())
            pad.SetNumber("")
            h.Add(pad)
            pad.SetPosition(pt(hx, hy))

        self.rect(0, 0, BOARD_W, BOARD_H, pcbnew.Edge_Cuts, 0.1)

        # 868 MHz module: one vertical lane per pin, at the pin's x. SPI and power come from the right
        # MCU row, CSN/GDO0/GDO2 from the left row under the MCU body. MISO jogs below the MCU because
        # its pin x would touch the right MCU row.
        for net in ["GND", "+3V3", "SCK", "MOSI", "CSN", "GDO0", "GDO2"]:
            mx, my = mcu_pos(NETS_MCU[net])
            lane = CC_X[{"+3V3": "VCC"}.get(net, net)]
            self.route(net, [(mx, my), (lane, my), (lane, CC_Y)])
        mx, my = mcu_pos(NETS_MCU["MISO"])
        miso_lane = mx + 1.38
        self.route("MISO", [(mx, my), (miso_lane, my), (miso_lane, CC433_Y - 1.5), (CC_X["MISO"], CC433_Y - 1.5),
                            (CC_X["MISO"], CC_Y)])

        # 433 MHz module. Top-row pins are reached from above, bottom-row pins from below, one lane
        # each. Shared nets tap the 868 MHz lanes; CSN/GDO0/GDO2 of this module come down lanes along
        # the left edge, left of the header. The two VCC and the two GND pads are tied together.
        y_top, y_bot = CC433_Y, CC433_Y + PITCH
        T = lambda name: cc433_pin(name, 0)
        B = lambda name: cc433_pin(name, 1)
        self.route("GND", [(CC_X["GND"], y_top - 5.5), (T("GND")[0], y_top - 5.5), T("GND")], start_via=True)
        self.route("+3V3", [(CC_X["VCC"], y_top - 4.7), (T("VCC")[0], y_top - 4.7), T("VCC")], start_via=True)
        self.route("MOSI", [(CC_X["MOSI"], y_top - 3.9), (T("SI")[0], y_top - 3.9), T("SI")], start_via=True)
        self.route("MISO", [(miso_lane, y_top - 3.1), (T("SO")[0], y_top - 3.1), T("SO")], start_via=True)
        mx, my = mcu_pos(NETS_MCU["CSN_433"])
        self.route("CSN_433", [(mx, my), (2.5, my), (2.5, y_top - 2.3), (T("CSN")[0], y_top - 2.3), T("CSN")])
        self.route("GND", [T("GND"), B("GND")])
        self.route("+3V3", [T("VCC"), B("VCC")])
        self.route("SCK", [(CC_X["SCK"], y_bot + 1.46), (B("SCK")[0], y_bot + 1.46), B("SCK")], start_via=True)
        mx, my = mcu_pos(NETS_MCU["GDO2_433"])
        self.route("GDO2_433", [(mx, my), (0.9, my), (0.9, y_bot + 2.26), (B("GDO2")[0], y_bot + 2.26), B("GDO2")])
        mx, my = mcu_pos(NETS_MCU["GDO0_433"])
        self.route("GDO0_433", [(mx, my), (1.7, my), (1.7, y_bot + 3.06), (B("GDO0")[0], y_bot + 3.06), B("GDO0")])

        # Silkscreen
        for pin in MCU_LEFT:
            x, y = mcu_pos(pin)
            self.text(pin, x - 2.6, y)
        for pin in MCU_RIGHT:
            x, y = mcu_pos(pin)
            self.text(pin, x + 2.9, y)
        self.text("USB-C", MCU_CX, y1 + 3.6, 0.9)
        self.text("C6 SuperMini", MCU_CX, MCU_CY + 4.5, 0.9)
        self.text("esp32 cc1101 v2", 4.5, 15.5, 0.8, angle=90)

        for pin in CC_PINS:
            self.text(pin, CC_X[pin], CC_Y + 2.8, 0.8, angle=90)
        self.text("CC1101 868 MHz", CC_CX, CC_Y + 9.0, 1.0)
        self.text("components up", CC_CX, CC_Y + 11.0)
        self.text("antenna down", CC_CX, CC_Y + 15.5)

        # Name of each pin next to its pad, as printed on the module: top row above, bottom row below
        for i, pin in enumerate(CC433_PINS):
            x, y = cc433_pos(i)
            if i % 2 == 0:
                self.text(pin, x, CC433_TOP - 0.3 - len(pin) * 0.38, 0.8, angle=90)  # above the module edge
            else:
                self.text(pin, x, y + 1.15 + len(pin) * 0.38, 0.8, angle=90)
        self.text("1", T("VCC")[0] + 1.75, y_top, 0.8)
        # The header drawn as a table: one box per pin, same layout as the pads, number and name inside
        self.text("header, top view", CC433_CX, y_bot + 6.5, 0.8)
        box_w, box_h = 3.3, 2.9
        gx0, gy0 = CC433_CX - 2.5 * box_w, y_bot + 7.6
        for i, pin in enumerate(CC433_PINS):
            col, row = 4 - i // 2, i % 2
            bx, by = gx0 + col * box_w, gy0 + row * box_h
            self.rect(bx, by, bx + box_w, by + box_h, pcbnew.F_SilkS, 0.16)
            self.text(str(i + 1), bx + box_w / 2, by + 0.85, 0.8)
            self.text(pin, bx + box_w / 2, by + 2.05, 0.8)
        self.text("top row: module edge", CC433_CX, gy0 + 2 * box_h + 1.2, 0.8)
        self.text("CC1101 433 MHz", CC433_CX, gy0 + 2 * box_h + 3.2, 1.0)
        self.text("components up", CC433_CX, y_bot + 20.5)
        self.text("SMA down", CC433_CX, BOARD_H - 2.0)

        self.board.SetFileName(self.board_file)
        pcbnew.SaveBoard(self.board_file, self.board)
        print("saved", self.board_file)

    # --- picture of the finished board (modules mounted) ---
    def mockup(self):
        from PIL import Image, ImageDraw, ImageFont

        s = 22  # pixels per mm
        margin = 6.0
        ant_len = 40.0
        W = int((BOARD_W + 2 * margin) * s)
        H = int((BOARD_H + ant_len + 2 * margin) * s)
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
        R(0, 0, BOARD_W, BOARD_H, r=1.0, fill=(23, 90, 50), outline=(15, 60, 33), width=3)
        for layer, x1, y1, x2, y2, w in self.tracks:
            if layer == pcbnew.F_Cu:
                d.line([P(x1, y1), P(x2, y2)], fill=(40, 120, 70), width=int(w * s))
        for hx, hy in HOLES:
            d.ellipse([P(hx - 1.1, hy - 1.1), P(hx + 1.1, hy + 1.1)], fill=(245, 245, 245), outline=(200, 170, 60), width=4)

        # ESP32-C6 SuperMini
        x1, y1 = MCU_CX - MCU_BODY_W / 2, MCU_CY - MCU_BODY_H / 2
        x2, y2 = MCU_CX + MCU_BODY_W / 2, MCU_CY + MCU_BODY_H / 2
        R(x1, y1, x2, y2, r=0.8, fill=(25, 25, 30), outline=(5, 5, 5), width=3)
        for pin in MCU_LEFT + MCU_RIGHT:
            px, py = mcu_pos(pin)
            R(px - 0.9, py - 0.75, px + 0.9, py + 0.75, r=0.3, fill=(214, 170, 60))
            d.ellipse([P(px - 0.45, py - 0.45), P(px + 0.45, py + 0.45)], fill=(120, 120, 120))
            used = net_of_mcu(pin) in NETS_MCU
            tx = px - 2.4 if pin in MCU_LEFT else px + 2.4
            label(pin, tx, py, 0.75, fill=(255, 220, 80) if used else (150, 150, 150), bold=used)
        R(MCU_CX - 4.5, y1 - 1.0, MCU_CX + 4.5, y1 + 6.5, r=1.2, fill=(200, 200, 205), outline=(140, 140, 145), width=3)
        R(MCU_CX - 2.8, MCU_CY - 1.0, MCU_CX + 2.8, MCU_CY + 4.6, r=0.3, fill=(45, 45, 50))
        label("ESP32-C6", MCU_CX, MCU_CY + 1.8, 0.7, fill=(200, 200, 200))
        R(MCU_CX + 2.0, y2 - 3.2, MCU_CX + 5.6, y2 - 1.4, r=0.2, fill=(200, 40, 40))
        for bx in (MCU_CX - 3.8, MCU_CX + 3.8):
            R(bx - 1.0, y1 + 7.4, bx + 1.0, y1 + 9.4, r=0.3, fill=(220, 220, 220))
        label("ESP32-C6 SuperMini", MCU_CX, MCU_CY + 7.2, 0.8)

        # CC1101 868 MHz module (green) with its spring antenna past the bottom edge
        cx1, cy1 = CC_CX - CC_BODY_W / 2, CC_Y - 1.2
        cx2, cy2 = CC_CX + CC_BODY_W / 2, cy1 + CC_BODY_H
        R(cx1, cy1, cx2, cy2, r=0.5, fill=(30, 140, 70), outline=(15, 90, 40), width=3)
        for pin in CC_PINS:
            px = CC_X[pin]
            R(px - 0.7, CC_Y - 0.7, px + 0.7, CC_Y + 0.7, r=0.2, fill=(214, 170, 60))
            d.ellipse([P(px - 0.35, CC_Y - 0.35), P(px + 0.35, CC_Y + 0.35)], fill=(120, 120, 120))
            label(pin, px, CC_Y + 2.6, 0.6)
        R(CC_CX - 2.0, CC_Y + 6.0, CC_CX + 2.0, CC_Y + 10.0, r=0.2, fill=(35, 35, 40))
        label("CC1101", CC_CX, CC_Y + 8.0, 0.6, fill=(200, 200, 200))
        R(CC_CX + 3.5, CC_Y + 6.5, CC_CX + 6.5, CC_Y + 8.0, r=0.5, fill=(200, 200, 205))
        label("868 MHz", CC_CX, CC_Y + 13.0, 0.9)
        ax = CC_CX + 5.5
        d.line([P(ax, cy2 - 1.0), P(ax, cy2 + 0.5)], fill=(184, 115, 51), width=int(0.6 * s))
        yy = cy2 + 0.5
        while yy < cy2 + 9.0:
            d.line([P(ax - 1.3, yy), P(ax + 1.3, yy + 0.5)], fill=(184, 115, 51), width=int(0.45 * s))
            yy += 0.7

        # CC1101 433 MHz module (blue) with SMA and antenna past the bottom edge
        bx1, bx2 = CC433_CX - CC433_BODY_W / 2, CC433_CX + CC433_BODY_W / 2
        by2 = CC433_TOP + CC433_BODY_H
        R(bx1, CC433_TOP, bx2, by2, r=0.5, fill=(30, 80, 170), outline=(15, 45, 110), width=3)
        for i, pin in enumerate(CC433_PINS):
            px, py = cc433_pos(i)
            R(px - 0.8, py - 0.8, px + 0.8, py + 0.8, r=0.2, fill=(214, 170, 60))
            d.ellipse([P(px - 0.4, py - 0.4), P(px + 0.4, py + 0.4)], fill=(120, 120, 120))
            label(pin, px, py + (-1.6 if i % 2 == 0 else 1.6), 0.55)
        label("1", cc433_pos(0)[0] + 1.8, CC433_Y, 0.7)
        R(CC433_CX - 2.5, CC433_Y + 7.0, CC433_CX + 2.5, CC433_Y + 12.0, r=0.2, fill=(35, 35, 40))
        label("CC1101", CC433_CX, CC433_Y + 9.5, 0.6, fill=(200, 200, 200))
        label("TI-CC1101 433M", CC433_CX, CC433_Y + 17.0, 0.9)
        R(CC433_CX - 3.0, by2 - 1.0, CC433_CX + 3.0, by2 + 7.0, r=0.3, fill=(214, 170, 60))
        R(CC433_CX - 4.0, by2 + 7.0, CC433_CX + 4.0, by2 + ant_len - 2.0, r=3.5, fill=(30, 30, 30))

        out = os.path.join(OUT_DIR, "mockup.png")
        img.save(out)
        print("saved", out, "|", ", ".join(f"{n} -> GPIO{p}" for n, p in NETS_MCU.items() if p.isdigit()))


if __name__ == "__main__":
    b = CarrierBuilder()
    b.build()
    b.mockup()
