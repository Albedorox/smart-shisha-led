"""Hilfsfunktionen: Symbole aus den KiCad-Bibliotheken lesen und eigene Kastensymbole erzeugen."""
import os
import re

KICAD_SYM = os.environ.get("KICAD_SYM", "/usr/share/kicad/symbols")
FONT = "(effects (font (size 1.27 1.27)))"


def block(text, start):
    depth = 0
    instr = False
    i = start
    while i < len(text):
        c = text[i]
        if c == '"' and text[i - 1] != "\\":
            instr = not instr
        elif not instr:
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
                if depth == 0:
                    return text[start:i + 1]
        i += 1
    raise ValueError("Klammern")


def read_symbol(lib, name):
    text = open(f"{KICAD_SYM}/{lib}.kicad_sym", encoding="utf-8").read()
    s = block(text, text.index(f'(symbol "{name}"'))
    ext = re.search(r'\(extends "([^"]+)"\)', s)
    if not ext:
        return s
    base = read_symbol(lib, ext.group(1))
    base = base.replace(f'(symbol "{ext.group(1)}', f'(symbol "{name}')
    for m in re.finditer(r'\(property "([^"]+)" "([^"]*)"', s):
        base = re.sub(r'\(property "%s" "[^"]*"' % re.escape(m.group(1)),
                      lambda _: f'(property "{m.group(1)}" "{m.group(2)}"', base, count=1)
    return base


def pins_of(sym):
    """Nummer → (x, y) in Bibliothekskoordinaten (y nach oben)."""
    out = {}
    for m in re.finditer(r"\(pin \w+ \w+", sym):
        b = block(sym, m.start())
        at = re.search(r"\(at ([-\d.]+) ([-\d.]+)", b)
        num = re.search(r'\(number "([^"]*)"', b).group(1)
        out[num] = (float(at.group(1)), float(at.group(2)))
    return out


def prop(name, value, x, y, hide=False, just=""):
    j = f" (justify {just})" if just else ""
    h = " (hide yes)" if hide else ""
    return f'(property "{name}" "{value}" (at {x:g} {y:g} 0){h} (effects (font (size 1.27 1.27)){j}))'


def box_symbol(name, ref, w, h, pins, desc="", datasheet="", hidden=()):
    """Kastensymbol. pins: Liste (Nummer, Name, Typ, Seite l/r/t/b, Position). hidden: gestapelte Zusatzpins."""
    L = 2.54
    out = [f'(symbol "{name}" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes)',
           prop("Reference", ref, -w, h + 1.27, just="left"), prop("Value", name, -w, -h - 1.27, just="left"),
           prop("Footprint", "", 0, 0, True), prop("Datasheet", datasheet, 0, 0, True), prop("Description", desc, 0, 0, True),
           f'(symbol "{name}_0_1" (rectangle (start {-w:g} {h:g}) (end {w:g} {-h:g}) (stroke (width 0.254) (type default)) (fill (type background))))',
           f'(symbol "{name}_1_1"']
    pos = {}
    for num, pname, typ, side, p in pins:
        x, y, a = {"l": (-w - L, p, 0), "r": (w + L, p, 180), "t": (p, h + L, 270), "b": (p, -h - L, 90)}[side]
        pos[num] = (x, y)
        hide = " (hide yes)" if num in hidden else ""
        out.append(f'(pin {typ} line (at {x:g} {y:g} {a}) (length {L}){hide} (name "{pname}" {FONT}) (number "{num}" {FONT}))')
    out.append("))")
    return "\n".join(out)


def esp32_c3_mini():
    gnd = ["1", "2", "11", "14"] + [str(i) for i in range(36, 54)]
    nc = ["4", "7", "9", "10", "15", "17", "24", "25", "28", "29", "32", "33", "34", "35"]
    left = [("8", "EN"), None, ("5", "IO2"), ("22", "IO8"), ("23", "IO9/BOOT"), None, ("26", "IO18/USB_D-"),
            ("27", "IO19/USB_D+"), None, ("30", "IO20/RXD0"), ("31", "IO21/TXD0")]
    right = [("18", "IO4"), ("19", "IO5"), None, ("20", "IO6"), ("21", "IO7"), ("6", "IO3"), None, ("12", "IO0"),
             ("13", "IO1"), ("16", "IO10")]
    pins = [("3", "3V3", "power_in", "t", 0)]
    for i, p in enumerate(left):
        if p:
            pins.append((p[0], p[1], "input" if p[1] == "EN" else "bidirectional", "l", 12.7 - 2.54 * i))
    for i, p in enumerate(right):
        if p:
            pins.append((p[0], p[1], "bidirectional", "r", 12.7 - 2.54 * i))
    for i, g in enumerate(gnd):
        pins.append((g, "GND", "power_in" if i == 0 else "passive", "b", 0))
    for i, n in enumerate(nc):
        pins.append((n, "NC", "no_connect", "b", -12.7 + 1.27 * i if i < 9 else -12.7 + 1.27 * (i + 3)))
    return box_symbol("ESP32-C3-MINI-1", "U", 17.78, 16.51, pins,
                      "WLAN/BLE-Modul mit PCB-Antenne, 4 MB Flash, CE-RED vorzertifiziert",
                      "https://documentation.espressif.com/esp32-c3-mini-1_datasheet_en.pdf", set(gnd[1:]) | set(nc))


CUSTOM = {
    "ESP32-C3-MINI-1": esp32_c3_mini(),
    "SY6280AAC": box_symbol("SY6280AAC", "U", 7.62, 5.08, [
        ("5", "IN", "power_in", "l", 2.54), ("4", "EN", "input", "l", -2.54), ("1", "OUT", "power_out", "r", 2.54),
        ("3", "ISET", "passive", "r", -2.54), ("2", "GND", "power_in", "b", 0)],
        "Lastschalter 2,4-5,5 V mit einstellbarer Strombegrenzung, I = 6800 / R", "https://www.lcsc.com/datasheet/C55136.pdf"),
    "LDL1117S33": box_symbol("LDL1117S33", "U", 7.62, 3.81, [
        ("3", "VIN", "power_in", "l", 0), ("2", "VOUT", "power_out", "r", 0), ("1", "GND", "power_in", "b", 0)],
        "LDO 3,3 V / 1,2 A, Eingang bis 18 V, Dropout 0,35 V, SOT-223", "https://www.st.com/resource/en/datasheet/ldl1117.pdf"),
    "74AHCT1G125": box_symbol("74AHCT1G125", "U", 7.62, 5.08, [
        ("2", "A", "input", "l", 2.54), ("1", "~{OE}", "input", "l", -2.54), ("4", "Y", "tri_state", "r", 2.54),
        ("5", "VCC", "power_in", "t", 0), ("3", "GND", "power_in", "b", 0)],
        "Treiber 3,3 V nach 5 V (TTL-Eingang)", "https://www.ti.com/lit/ds/symlink/sn74ahct1g125.pdf"),
    "USBLC6-2SC6": box_symbol("USBLC6-2SC6", "U", 7.62, 5.08, [
        ("1", "I/O1", "passive", "l", 2.54), ("3", "I/O2", "passive", "l", -2.54), ("6", "I/O1", "passive", "r", 2.54),
        ("4", "I/O2", "passive", "r", -2.54), ("5", "VBUS", "passive", "t", 0), ("2", "GND", "passive", "b", 0)],
        "ESD-Schutz USB 2.0", "https://www.st.com/resource/en/datasheet/usblc6-2.pdf"),
    "LIS2DW12": box_symbol("LIS2DW12", "U", 10.16, 7.62, [
        ("1", "SCL", "input", "l", 5.08), ("4", "SDA", "bidirectional", "l", 2.54), ("3", "SA0", "input", "l", -2.54),
        ("2", "CS", "input", "l", -5.08), ("12", "INT1", "output", "r", 5.08), ("11", "INT2", "output", "r", 2.54),
        ("9", "VDD", "power_in", "t", -2.54), ("10", "VDD_IO", "power_in", "t", 2.54), ("6", "GND", "power_in", "b", -2.54),
        ("8", "GND", "power_in", "b", 0), ("7", "RES", "passive", "b", 2.54), ("5", "NC", "passive", "b", 5.08)],
        "3-Achsen-Beschleunigungssensor, 90 ug/rtHz, I2C 0x19", "https://www.st.com/resource/en/datasheet/lis2dw12.pdf"),
}
LIB_TEXT = '(kicad_symbol_lib (version 20251024) (generator "shishaled")\n' + "\n".join(CUSTOM.values()) + "\n)\n"
