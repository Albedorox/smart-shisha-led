# Vertragstest der Duell-API gegen den Emulator (echte web_api.cpp + duel.cpp, Züge über den SW-420-Pfad)
# Aufruf: python3 api_test_duel.py [http://127.0.0.1:8080]  (Emulator frisch starten, kein Spiel aktiv)
import json, time, urllib.request, sys
B = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:8080"
time.sleep(2)  # Boot-Komet abwarten
fails = 0
def call(method, path, body=None, ctype="application/json", raw=None):
    data = raw if raw is not None else (json.dumps(body).encode() if body is not None else None)
    rq = urllib.request.Request(B + path, data=data, method=method)
    if data is not None: rq.add_header("Content-Type", ctype)
    try:
        with urllib.request.urlopen(rq) as r: return r.status, json.loads(r.read())
    except urllib.error.HTTPError as e: return e.code, json.loads(e.read())
def check(name, cond, info=""):
    global fails
    if not cond: fails += 1; print("FEHLER", name, info)
    else: print("  ok ", name)
def err(st, j): return (st, j.get("error", {}).get("code"))
def act(**b): return call("POST", "/api/duel/action", b)
def wait_state(s, timeout=10):
    end = time.time() + timeout
    while time.time() < end:
        j = call("GET", "/api/duel")[1]
        if j["state"] == s: return j
        time.sleep(0.05)
    return call("GET", "/api/duel")[1]
def pull(ms):
    call("POST", "/emu/pull?ms=%d" % ms)

st, j = call("GET", "/api/duel")
check("kein Duell", st == 200 and j["state"] == "off" and j["players"] == [] and j["turns"] == [], j)
check("Status-Kurzfassung", call("GET", "/api/status")[1]["duel"]["state"] == "off")
check("GET auf action → 405", call("GET", "/api/duel/action")[0] == 405)
check("Aktion fehlt", err(*act(a="A")) == (400, "invalid_type"))
check("unbekannte Aktion", err(*act(action="boom")) == (400, "out_of_range"))
check("Namen fehlen", err(*act(action="start", a="Mia")) == (400, "invalid_name"))
check("gleiche Namen", err(*act(action="start", a="Mia", b="MIA")) == (409, "name_taken"))
check("gleiche Farben", err(*act(action="start", a="Mia", b="Tom", colorA=2, colorB=2)) == (409, "color_taken"))
check("Runden außerhalb", err(*act(action="start", a="Mia", b="Tom", rounds=9)) == (400, "out_of_range"))
check("unbekanntes Feld", err(*act(action="start", a="Mia", b="Tom", x=1)) == (400, "unknown_field"))
check("Revanche ohne Spiel", err(*act(action="rematch")) == (409, "no_duel"))
check("Ende ohne Bestätigung", err(*act(action="end")) == (400, "confirmation_required"))

# Roulette läuft → Duell geht nicht, und umgekehrt
call("POST", "/api/roulette/join", {"id": "aaaaaaa1", "name": "Black"})
check("Roulette blockiert Duell", err(*act(action="start", a="Mia", b="Tom")) == (409, "other_game"))
call("POST", "/api/roulette/action", {"action": "end", "confirm": True})

st, j = act(action="start", a="Mia", b="Tom", colorA=3, colorB=6, rounds=3)
check("Start", st == 200 and j["state"] == "ready" and j["round"] == 1 and j["side"] == 0 and j["rounds"] == 3
      and [p["color"] for p in j["players"]] == [3, 6] and j["targetMs"] in (1500, 2000, 2500, 3000), j)
check("Duell blockiert Roulette", err(*call("POST", "/api/roulette/join", {"id": "aaaaaaa1", "name": "Black"})) == (409, "other_game"))
time.sleep(0.1)
check("Ring gehört dem Duell", call("GET", "/api/status")[1]["led"]["effect"] == "duel")

target = j["targetMs"]
pull(target)
jp = wait_state("pulling", 3)
check("Zug erkannt", jp["state"] == "pulling" and jp["pullMs"] >= 0, jp)
js = wait_state("scored", target / 1000 + 4)
t = js["turns"][0] if js["turns"] else None
check("Zug gewertet", js["state"] == "scored" and t and t[0] == 0 and t[2] == target and abs(t[3] - target) < 150 and t[4] == 3, js)
check("Wolke Richtung A", js["pos"] == 3 and js["players"][0]["points"] == 3, js)
check("Zählt nicht: falsche Nummer", err(*act(action="redo", turn=5)) == (409, "stale"))
st, jr = act(action="redo", turn=1)
check("Zählt nicht", st == 200 and jr["state"] == "ready" and jr["side"] == 0 and jr["pos"] == 0 and jr["turns"] == [], jr)

# Ganzes Duell: A immer genau, B weit daneben → A gewinnt durch K.o. nach Runde 2
for i in range(4):
    j = wait_state("ready", 8)
    side, target = j["side"], j["targetMs"]
    pull(target if side == 0 else target + 1500)
    wait_state("scored", 8)
j = wait_state("over", 8)
check("Duell vorbei", j["state"] == "over" and j["winner"] == 0 and j["pos"] >= 6 and len(j["turns"]) == 4, j)
check("B weit daneben: keine Punkte", j["players"][1]["points"] == 0, j)
st, j = act(action="rematch")
check("Revanche", st == 200 and j["state"] == "ready" and j["side"] == 1 and j["turns"] == [] and j["pos"] == 0, j)
st, j = act(action="end", confirm=True)
check("Ende", st == 200 and j["state"] == "off")
time.sleep(0.1)
check("Ring wieder normal", call("GET", "/api/status")[1]["led"]["effect"] != "duel")

print("\n%d Fehler" % fails)
sys.exit(1 if fails else 0)
