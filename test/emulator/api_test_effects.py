# Vertragstest des Modus „Effekte“ gegen den Emulator (echte web_api.cpp + ambient_fx.cpp)
# Aufruf: python3 api_test_effects.py [http://127.0.0.1:8080]  (Emulator frisch starten, kein Spiel aktiv)
import json, time, urllib.request, sys
B = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:8080"
time.sleep(2)  # Boot-Komet abwarten
fails = 0
def raw(method, path, body=None):
    data = json.dumps(body).encode() if body is not None else None
    rq = urllib.request.Request(B + path, data=data, method=method)
    if data is not None: rq.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(rq) as r: return r.status, r.read()
    except urllib.error.HTTPError as e: return e.code, e.read()
def call(*a):
    st, b = raw(*a)
    return st, json.loads(b)
def check(name, cond, info=""):
    global fails
    if not cond: fails += 1; print("FEHLER", name, info)
    else: print("  ok ", name)
def err(st, j): return (st, j.get("error", {}).get("code"), j.get("error", {}).get("field"))
def cfg(**b): return call("POST", "/api/config", b)
def status(): return call("GET", "/api/status")[1]
def ring(): return json.dumps(call("GET", "/emu/ring")[1]["px"])

c = status()["config"]
check("Standard", c["mode"] == "smart" and c["effect"] == "rainbow" and c["effectSpeed"] == 50, c)
check("ohne Effekt keine Effektzeit", "t" not in status()["led"])
time.sleep(1.5)
g, px = status()["led"], json.loads(ring())
green = [p[1] for p in px]
check("Glimmen: ganzer Ring, gleich hell", g["glow"] and 2 < g["glowLevel"] < 13 and min(green) >= 2
      and max(green) - min(green) <= 1 and all(p[0] == p[2] == 0 for p in px), (g, px))
cfg(idleGlow=False); time.sleep(0.05)
check("Glimmen abschaltbar", not status()["led"]["on"] and json.loads(ring()) == [[0, 0, 0]] * 24)
cfg(idleGlow=True)
check("unbekannter Effekt", err(*cfg(effect="strobe")) == (400, "out_of_range", "effect"))
check("Effekt kein Text", err(*cfg(effect=3)) == (400, "invalid_type", "effect"))
for v in (0, 101, -1): check("Tempo %d" % v, err(*cfg(effectSpeed=v)) == (400, "out_of_range", "effectSpeed"))
check("Tempo kein Ganzzahlwert", err(*cfg(effectSpeed="50"))[:2] == (400, "invalid_type"))

for e in ("rainbow", "fireworks", "balls", "fire", "ocean", "sparkle", "meteor", "chase", "breathe", "colorloop"):
    st, j = cfg(mode="effect", effect=e, effectSpeed=60)
    seen = set()
    for _ in range(12):
        time.sleep(0.05)
        seen.add(ring())
    led = status()["led"]
    check("Ring bewegt sich: " + e, st == 200 and j["config"]["effect"] == e and len(seen) >= 4
          and led["effect"] == "ambient" and led["effectiveBrightness"] == 64, (len(seen), led))

def rate(speed):
    cfg(effectSpeed=speed); time.sleep(0.05)
    a = status(); time.sleep(1); b = status()
    return (b["led"]["t"] - a["led"]["t"]) / (b["uptimeMs"] - a["uptimeMs"])
r = [rate(25), rate(50), rate(100)]
check("Tempo wirkt", abs(r[0] - 0.5) < 0.05 and abs(r[1] - 1) < 0.1 and abs(r[2] - 4) < 0.4, r)

cfg(brightness=0); time.sleep(0.05)
check("Helligkeit 0 dunkel", status()["led"]["effectiveBrightness"] == 0)
cfg(brightness=255, effect="breathe", steadyColor={"r": 255, "g": 255, "b": 255}); time.sleep(0.05)
led = status()["led"]
check("Stromgrenze gemeldet", led["limited"] and led["effectiveBrightness"] < 100, led)

n = status()["session"]["pullCount"]
call("POST", "/emu/pull?ms=1000"); time.sleep(0.6)
s = status()
check("Zug läuft neben dem Effekt", s["phase"] == "pull" and s["led"]["effect"] == "ambient", s["led"])
time.sleep(2.2)
check("Zug gezählt", status()["session"]["pullCount"] == n + 1)

call("POST", "/api/duel/action", {"action": "start", "a": "Mia", "b": "Tom"}); time.sleep(0.05)
check("Spiel hat Vorrang", status()["led"]["effect"] == "duel")
call("POST", "/api/duel/action", {"action": "end", "confirm": True}); time.sleep(0.05)
check("danach wieder Effekt", status()["led"]["effect"] == "ambient")
cfg(mode="off"); time.sleep(0.05)
s = status()["led"]
check("Aus ist aus", s["effect"] == "none" and not s["on"], s)
st, j = call("POST", "/api/config", {"reset": "lighting"})
check("Reset Beleuchtung", j["config"]["mode"] == "smart" and j["config"]["effect"] == "rainbow" and j["config"]["effectSpeed"] == 50, j)

print("\n%d Fehler" % fails)
sys.exit(1 if fails else 0)
