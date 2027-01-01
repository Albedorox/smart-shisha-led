"""Stückliste und Netze des ShishaLed-Mainboards v1 (gemeinsame Quelle für Schaltplan, Platine, BOM)."""

FP = "ShishaLed:"
R0603 = "Resistor_SMD:R_0603_1608Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"

# Bauteiltyp: Symbol, Wert, Footprint, LCSC, Hersteller-Nr., Hersteller, JLC-Klasse, Preis USD (Staffel klein), Quelle geprüft
T = {
    "ESP": ("ShishaLed:ESP32-C3-MINI-1", "ESP32-C3-MINI-1-H4X", FP + "ESP32-C3-MINI-1", "C41349510", "ESP32-C3-MINI-1-H4X", "Espressif"),
    "LDO": ("ShishaLed:LDL1117S33", "LDL1117S33R", "Package_TO_SOT_SMD:SOT-223-3_TabPin2", "C435835", "LDL1117S33R", "ST"),
    "SW5": ("ShishaLed:SY6280AAC", "SY6280AAC", "Package_TO_SOT_SMD:SOT-23-5", "C55136", "SY6280AAC", "Silergy"),
    "BUF": ("ShishaLed:74AHCT1G125", "74AHCT1G125", "Package_TO_SOT_SMD:SOT-23-5", "C7484", "SN74AHCT1G125DBVR", "TI"),
    "ACC": ("ShishaLed:LIS2DW12", "LIS2DW12TR", "Package_LGA:LGA-12_2x2mm_P0.5mm", "C189624", "LIS2DW12TR", "ST"),
    "ESD": ("ShishaLed:USBLC6-2SC6", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6", "C7519", "USBLC6-2SC6", "ST"),
    "USB": ("Connector:USB_C_Receptacle_USB2.0_16P", "USB-C 16P", FP + "USB_C_HRO_TYPE-C-31-M-12", "C165948", "TYPE-C-31-M-12", "Korean Hroparts"),
    "JST": ("Connector_Generic:Conn_01x03", "LED-Ring", "Connector_JST:JST_PH_S3B-PH-SM4-TB_1x03-1MP_P2.00mm_Horizontal", "C265101", "S3B-PH-SM4-TB(LF)(SN)", "JST"),
    "HDR": ("Connector_Generic:Conn_01x07", "Erweiterung", FP + "Loetreihe_1x07_P2.54mm", "", "", ""),
    "PTC": ("Device:Polyfuse", "1,5 A / 6 V", "Fuse:Fuse_1206_3216Metric", "C20802", "SMD1206P150TF", "RUILON"),
    "TVS": ("Diode:SMF5V0A", "SMF5.0A", "Diode_SMD:D_SOD-123F", "C2857263", "SMF5.0A", "JSMSEMI"),
    "LED": ("Device:LED", "grün", "LED_SMD:LED_0603_1608Metric", "C965804", "XL-1608UGC-04", "XINGLIGHT"),
    "FB": ("Device:FerriteBead", "120R / 3 A", "Inductor_SMD:L_0805_2012Metric", "C79382", "BLM21PG121SN1D", "Murata"),
    "BTN": ("Switch:SW_Push", "Taster", "Button_Switch_SMD:SW_SPST_TS-1088-xR020", "C720477", "TS-1088-AR02016", "XUNPU"),
    "C220u": ("Device:C_Polarized", "220u / 10 V", "Capacitor_SMD:CP_Elec_6.3x5.9", "C311623", "OVZ221M1ATR-0606", "Lelon"),
    "C10u": ("Device:C", "10u / 25 V", C0805, "C15850", "CL21A106KAYNNNE", "Samsung"),
    "C1u": ("Device:C", "1u / 50 V", C0603, "C15849", "CL10A105KB8NNNC", "Samsung"),
    "C100n": ("Device:C", "100n / 50 V", C0603, "C14663", "CC0603KRX7R9BB104", "YAGEO"),
    "R330": ("Device:R", "330", R0603, "C23138", "0603WAF3300T5E", "UNI-ROYAL"),
    "R3k9": ("Device:R", "3k9", R0603, "C23018", "0603WAF3901T5E", "UNI-ROYAL"),
    "R5k1": ("Device:R", "5k1", R0603, "C23186", "0603WAF5101T5E", "UNI-ROYAL"),
    "R10k": ("Device:R", "10k", R0603, "C25804", "0603WAF1002T5E", "UNI-ROYAL"),
    "TP": ("Connector:TestPoint", "", "TestPoint:TestPoint_Pad_D1.5mm", "", "", ""),
    "HOLE": ("Mechanical:MountingHole", "", "", "", "", ""),
}

G, P5, P3 = "GND", "+5V", "+3V3"
# Ref: (Typ, {Pin: Netz}, Beschreibung)
PARTS = {
    "J1": ("USB", {"A1": G, "A4": "VBUS", "A5": "CC1", "A6": "USB_DP", "A7": "USB_DN", "A8": None, "A9": "VBUS", "A12": G,
                   "B1": G, "B4": "VBUS", "B5": "CC2", "B6": "USB_DP", "B7": "USB_DN", "B8": None, "B9": "VBUS", "B12": G, "SH": G},
           "USB-C: Strom und Programmieren"),
    "F1": ("PTC", {"1": "VBUS", "2": P5}, "Sicherung, stellt sich selbst zurück"),
    "D1": ("TVS", {"1": P5, "2": G}, "Überspannungsschutz"),
    "U6": ("ESD", {"1": "USB_DN", "6": "USB_DN", "3": "USB_DP", "4": "USB_DP", "5": "VBUS", "2": G}, "ESD-Schutz USB-Daten"),
    "R1": ("R5k1", {"1": "CC1", "2": G}, "USB-C: fordert 5 V an"),
    "R2": ("R5k1", {"1": "CC2", "2": G}, "USB-C: fordert 5 V an"),
    "C1": ("C220u", {"1": P5, "2": G}, "Puffer 5 V, dämpft Einstecken"),
    "C3": ("C10u", {"1": P5, "2": G}, "Eingang U3"),
    "C10": ("C100n", {"1": P5, "2": G}, "Eingang 5 V"),
    "U3": ("SW5", {"5": P5, "4": "LED_EN", "1": "+5V_LED", "3": "ISET", "2": G}, "Schalter LED-Ring, Grenze ca. 1,7 A"),
    "R3": ("R3k9", {"1": "ISET", "2": G}, "Stromgrenze 6800/3900 = 1,74 A"),
    "R4": ("R10k", {"1": P3, "2": "LED_EN"}, "LED-Ring standardmäßig an"),
    "C2": ("C220u", {"1": "+5V_LED", "2": G}, "Puffer LED-Ring (ersetzt den Elko am Ring)"),
    "FB1": ("FB", {"1": "+5V_LED", "2": "+5V_RING"}, "Entstörung LED-Leitung"),
    "C8": ("C10u", {"1": "+5V_RING", "2": G}, "am Ringstecker"),
    "C11": ("C100n", {"1": "+5V_RING", "2": G}, "am Ringstecker"),
    "J2": ("JST", {"1": "+5V_RING", "2": "LED_DIN", "3": G, "MP": G}, "LED-Ring: 5V, DIN, GND (JST PH 2,0)"),
    "U2": ("LDO", {"3": P5, "2": P3, "1": G}, "Regler 3,3 V"),
    "C4": ("C10u", {"1": P5, "2": G}, "Eingang U2"),
    "C5": ("C10u", {"1": P3, "2": G}, "Ausgang U2"),
    "R5": ("R5k1", {"1": P3, "2": "PWR_LED"}, "Kontroll-LED, absichtlich schwach"),
    "D2": ("LED", {"2": "PWR_LED", "1": G}, "leuchtet, wenn 3,3 V da sind"),
    "U1": ("ESP", dict([("3", P3), ("8", "EN"), ("5", "IO2"), ("22", "IO8"), ("23", "BOOT"), ("26", "USB_DN"), ("27", "USB_DP"),
                        ("30", "RXD"), ("31", "TXD"), ("18", "LED_DATA"), ("19", "LED_EN"), ("20", "SDA"), ("21", "SCL"),
                        ("6", "ACC_INT1"), ("12", "IO0"), ("13", "IO1"), ("16", "IO10")]
                       + [(n, None) for n in "4 7 9 10 15 17 24 25 28 29 32 33 34 35".split()]
                       + [(n, G) for n in ["1", "2", "11", "14"] + [str(i) for i in range(36, 54)]]), "Mikrocontroller mit WLAN"),
    "C6": ("C10u", {"1": P3, "2": G}, "am Modul"),
    "C12": ("C100n", {"1": P3, "2": G}, "am Modul"),
    "R6": ("R10k", {"1": P3, "2": "EN"}, "Reset-Verzögerung"),
    "C9": ("C1u", {"1": "EN", "2": G}, "Reset-Verzögerung"),
    "SW2": ("BTN", {"1": "EN", "2": G}, "RESET"),
    "R7": ("R10k", {"1": P3, "2": "BOOT"}, "Strapping"),
    "SW1": ("BTN", {"1": "BOOT", "2": G}, "BOOT"),
    "R8": ("R10k", {"1": P3, "2": "IO8"}, "Strapping"),
    "R9": ("R10k", {"1": P3, "2": "IO2"}, "Strapping"),
    "R10": ("R10k", {"1": "IO0", "2": G}, "IO0 ruhig, wenn kein SW-420 dran ist"),
    "U4": ("BUF", {"2": "LED_DATA", "1": G, "4": "LED_DATA_5V", "5": "+5V_LED", "3": G}, "Pegelwandler 3,3 V -> 5 V"),
    "C13": ("C100n", {"1": "+5V_LED", "2": G}, "an U4"),
    "R11": ("R10k", {"1": "LED_DATA", "2": G}, "Ring bleibt beim Start dunkel"),
    "R12": ("R330", {"1": "LED_DATA_5V", "2": "LED_DIN"}, "Dämpfung Datenleitung"),
    "FB2": ("FB", {"1": P3, "2": "+3V3_S"}, "Entstörung Sensor"),
    "C7": ("C10u", {"1": "+3V3_S", "2": G}, "am Sensor"),
    "C14": ("C100n", {"1": "+3V3_S", "2": G}, "am Sensor"),
    "U5": ("ACC", {"1": "SCL", "4": "SDA", "3": "+3V3_S", "2": "+3V3_S", "12": "ACC_INT1", "11": None, "9": "+3V3_S", "10": "+3V3_S",
                   "6": G, "8": G, "7": G, "5": G}, "Beschleunigungssensor, I2C 0x19"),
    "R13": ("R5k1", {"1": P3, "2": "SDA"}, "I2C"),
    "R14": ("R5k1", {"1": P3, "2": "SCL"}, "I2C"),
    "J3": ("HDR", {"1": G, "2": P3, "3": "SDA", "4": "SCL", "5": "IO0", "6": "IO1", "7": "IO10"}, "nicht bestückt: Lötreihe für Zusätze"),
}
for i, (net, name) in enumerate([("VBUS", "VBUS"), (P5, "5V"), ("+5V_LED", "5V LED"), (P3, "3V3"), (G, "GND"), ("EN", "EN"),
                                 ("BOOT", "BOOT"), ("TXD", "TXD"), ("RXD", "RXD"), ("LED_DATA_5V", "DATA")], 1):
    PARTS[f"TP{i}"] = ("TP", {"1": net}, name)
HOLES = {"H1": "MountingHole:MountingHole_2.7mm_M2.5", "H2": "MountingHole:MountingHole_2.7mm_M2.5",
         "H3": "MountingHole:MountingHole_2.7mm_M2.5", "H4": "MountingHole:MountingHole_2.7mm_M2.5"}
DNP = {"J3"}
NO_BOM = {r for r in PARTS if r.startswith("TP")} | set(HOLES)
