# Vertragstest der API von „Bauchgefühl“ gegen den Emulator (echte web_api.cpp + feel.cpp)
# Aufruf: python3 api_test_feel.py [http://127.0.0.1:8080]  (Emulator frisch starten, kein Spiel aktiv)
import json, time, urllib.request, sys
B = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:8080"
time.sleep(2)  # Boot-Komet abwarten
fails = 0
def call(method, path, body=None):
    data = json.dumps(body).encode() if body is not None else None
    rq = urllib.request.Request(B + path, data=data, method=method)
    if data is not None: rq.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(rq) as r: return r.status, json.loads(r.read())
    except urllib.error.HTTPError as e: return e.code, json.loads(e.read())
def check(name, cond, info=""):
    global fails
    if not cond: fails += 1; print("FEHLER", name, info)
    else: print("  ok ", name)
def err(st, j): return (st, j.get("error", {}).get("code"))
def act(**b): return call("POST", "/api/feel/action", b)
def get(me=None): return call("GET", "/api/feel" + ("?id=" + me if me else ""))[1]
def wait_state(s, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        j = get()
        if j["state"] == s: return j
        time.sleep(0.05)
    return get()
def ring(): return call("GET", "/emu/ring")[1]
MIA, TOM, ALI, LEA = "ccccccc1", "ccccccc2", "ccccccc3", "ccccccc4"
IDS = {}

st, j = call("GET", "/api/feel")
check("kein Spiel", st == 200 and j["state"] == "off" and j["players"] == [] and j["me"] is None, j)
check("Status-Kurzfassung", call("GET", "/api/status")[1]["feel"]["state"] == "off")
check("GET auf action → 405", call("GET", "/api/feel/action")[0] == 405)
check("Aktion fehlt", err(*act(round=0)) == (400, "invalid_type"))
check("Runde fehlt", err(*act(action="next", q=3)) == (400, "invalid_type"))
check("Karte zu groß", err(*act(action="next", q=5000, round=0)) == (400, "out_of_range"))
check("zu wenige", err(*act(action="next", q=3, round=0)) == (409, "too_few_players"))
check("unbekanntes Feld", err(*call("POST", "/api/feel/join", {"id": MIA, "name": "Mia", "x": 1})) == (400, "unknown_field"))
check("Team ungültig", err(*call("POST", "/api/feel/join", {"id": MIA, "name": "Mia", "team": 3})) == (400, "out_of_range"))

# anderes Spiel läuft → kein Beitritt, und umgekehrt
call("POST", "/api/vote/join", {"id": "ddddddd1", "name": "Black"})
check("Wer würde eher blockiert", err(*call("POST", "/api/feel/join", {"id": MIA, "name": "Mia"})) == (409, "other_game"))
call("POST", "/api/vote/action", {"action": "end", "confirm": True})

st, j = call("POST", "/api/feel/join", {"id": MIA, "name": "Mia"})
check("Beitritt", st == 200 and j["state"] == "lobby" and j["me"]["uid"] == j["players"][0]["uid"], j)
check("Roulette jetzt blockiert", err(*call("POST", "/api/roulette/join", {"id": "ddddddd1", "name": "B"})) == (409, "other_game"))
check("Duell jetzt blockiert", err(*call("POST", "/api/duel/action", {"action": "start", "a": "A", "b": "B"})) == (409, "other_game"))
check("Wer würde eher jetzt blockiert", err(*call("POST", "/api/vote/join", {"id": "ddddddd1", "name": "B"})) == (409, "other_game"))
st, j = call("POST", "/api/feel/join", {"id": TOM, "name": "Tom"})
st, j = call("POST", "/api/feel/join", {"id": ALI, "name": "Ali"})
check("drei Spieler", len(j["players"]) == 3 and j["enough"], j)
for p, sid in zip(j["players"], [MIA, TOM, ALI]): IDS[p["uid"]] = sid
time.sleep(0.1)
check("Ring zeigt Segmente", call("GET", "/api/status")[1]["led"]["effect"] == "feel")

st, j = act(action="next", q=3, round=0, id=MIA)
check("erste Runde", st == 200 and j["state"] == "guess" and j["turn"] == 1 and j["partie"] == 1 and j["q"] == 3, j)
seer = IDS[j["seer"]]
others = [i for i in (MIA, TOM, ALI) if i != seer]
r = j["round"]
check("Ziel nur für den Hellseher", get(seer)["target"] is not None and get(others[0])["target"] is None and get()["target"] is None)
check("me.seer", get(seer)["me"]["seer"] is True and get(others[0])["me"]["seer"] is False)
target = get(seer)["target"]
check("Hellseher schiebt nicht", err(*act(action="move", id=seer, pos=10, round=r)) == (409, "psychic"))
check("pos fehlt", err(*act(action="move", id=others[0], round=r)) == (400, "out_of_range"))
check("pos zu groß", err(*act(action="move", id=others[0], pos=101, round=r)) == (400, "out_of_range"))
check("alte Runde", err(*act(action="move", id=others[0], pos=10, round=r + 5)) == (409, "stale"))
check("Karte nur Hellseher", err(*act(action="card", id=others[0], q=7, round=r)) == (409, "not_psychic"))
st, j = act(action="card", id=seer, q=7, round=r)
check("Karte getauscht", st == 200 and j["q"] == 7 and j["target"] == target, j)
st, j = act(action="clue", id=seer, text=" Kaffee ", round=r)
check("Hinweis", st == 200 and j["clue"] == "Kaffee", j)
check("Hinweis zu lang", err(*act(action="clue", id=seer, text="x" * 41, round=r)) == (400, "invalid_clue"))
st, j = act(action="move", id=others[0], pos=target, round=r)
check("geschoben", st == 200 and j["pos"] == target and j["mover"] != 0, j)
st, j = act(action="lock", id=others[1], round=r)
check("eingeloggt", st == 200 and j["state"] == "locked" and j["ready"] and j["autoInMs"] > 0, j)
check("nach Einloggen kein Schieben", err(*act(action="move", id=others[0], pos=1, round=r)) == (409, "wrong_state"))
st, j = act(action="unlock", id=others[0], round=r)
check("entsperrt", st == 200 and j["state"] == "guess", j)
act(action="lock", id=others[0], round=r)
# Zug löst auf
call("POST", "/emu/pull?ms=1500")
j = wait_state("reveal", 3)
check("Zug löst auf", j["state"] == "reveal" and j["by"] == "pull" and j["points"] == 4 and j["target"] == target, j)
check("Ziel jetzt für alle", get()["target"] == target)
check("Beitritt während Auflösung", err(*call("POST", "/api/feel/join", {"id": LEA, "name": "Lea"})) == (409, "busy"))
j = wait_state("result", 8)
check("Ergebnis", j["state"] == "result" and j["score"][0] == 4 and len(j["history"]) == 1, j)
h = j["history"][0]
check("Rückblick-Zeile", h[0] == 7 and h[1] == target and h[2] == target and h[3] == 4 and h[8] == "Kaffee", h)
check("Hellseher-Punkte", next(p for p in j["players"] if IDS[p["uid"]] == seer)["seer"] == 4)

# Einstellungen
check("Runden zu wenig", err(*call("POST", "/api/feel/settings", {"rounds": 2})) == (400, "out_of_range"))
check("Kartenarten leer", err(*call("POST", "/api/feel/settings", {"cats": 0})) == (400, "out_of_range"))
check("leeres Update", err(*call("POST", "/api/feel/settings", {})) == (400, "empty_patch"))
st, j = call("POST", "/api/feel/settings", {"rounds": 3, "mirror": True, "pullReveal": False})
check("Einstellungen", st == 200 and j["settings"]["rounds"] == 3 and j["settings"]["mirror"] and not j["settings"]["pullReveal"], j)
check("Teams mitten in der Partie", err(*call("POST", "/api/feel/settings", {"teams": True})) == (409, "busy"))

# Rest der Partie: Auto-Auflösung, weit daneben
for k in range(2):
    j = get()
    st, j = act(action="next", q=10 + k, round=j["round"], id=MIA)
    seer = IDS[j["seer"]]; g = [i for i in (MIA, TOM, ALI) if i != seer][0]
    t = get(seer)["target"]
    act(action="move", id=g, pos=0 if t > 50 else 100, round=j["round"])
    act(action="lock", id=g, round=j["round"])
    call("POST", "/emu/pull?ms=1500")
    time.sleep(0.5)
    check(f"Zug löst nicht auf (aus) {k}", get()["state"] == "locked")
    j = wait_state("reveal", 8)
    check(f"Auto-Auflösung {k}", j["by"] == "auto" and j["points"] == 0, j)
    if k == 0: wait_state("result", 8)
j = wait_state("over", 8)
check("Partie vorbei", j["state"] == "over" and j["score"][0] == 4 and j["best"] == 4 and j["newBest"] and j["maxScore"] == 12, j)
st, j = act(action="next", q=1, round=j["round"], id=MIA)
check("neue Partie", st == 200 and j["partie"] == 2 and j["turn"] == 1 and j["score"] == [0, 0] and j["history"] == [], j)

# Team-Modus
call("POST", "/api/feel/action", {"action": "end", "confirm": True})
for sid, n in ((MIA, "Mia"), (TOM, "Tom"), (ALI, "Ali")): call("POST", "/api/feel/join", {"id": sid, "name": n})
st, j = call("POST", "/api/feel/settings", {"teams": True})
check("Teams an", st == 200 and j["settings"]["teams"], j)
check("Team zu klein", err(*act(action="next", q=1, round=j["round"])) == (409, "too_few_players"))
st, j = call("POST", "/api/feel/join", {"id": LEA, "name": "Lea"})
IDS = {p["uid"]: s for p, s in zip(j["players"], [MIA, TOM, ALI, LEA])}
team = {IDS[p["uid"]]: p["team"] for p in j["players"]}
check("Teams ausgeglichen", sorted(team.values()) == [0, 0, 1, 1], team)
st, j = act(action="next", q=1, round=j["round"], id=MIA)
seer = IDS[j["seer"]]; r = j["round"]
mates = [i for i in team if team[i] == team[seer] and i != seer]
opp = [i for i in team if team[i] != team[seer]]
check("Gegner schiebt nicht", err(*act(action="move", id=opp[0], pos=20, round=r)) == (409, "wrong_team"))
act(action="move", id=mates[0], pos=50, round=r)
act(action="lock", id=mates[0], round=r)
check("ohne Tipp kein Auflösen", err(*act(action="reveal", round=r)) == (409, "no_side"))
check("Tipp vom eigenen Team", err(*act(action="side", id=mates[0], side=0, round=r)) == (409, "wrong_team"))
st, j = act(action="side", id=opp[0], side=1, round=r)
check("Tipp", st == 200 and j["side"] == 1 and j["ready"], j)
st, j = act(action="reveal", round=r)
check("aufgelöst per Knopf", st == 200 and j["state"] == "reveal" and j["by"] == "button", j)

# Eigene Karten
check("Karte ohne Trenner", err(*call("POST", "/api/feel/cards", {"add": "kalt"})) == (400, "invalid_card"))
st, j = call("POST", "/api/feel/cards", {"add": "Langweilig | Spannend"})
check("Karte hinzu", st == 200 and j["cards"][0]["text"] == "Langweilig|Spannend" and j["max"] == 15, j)
cid = j["cards"][0]["id"]
st, j = call("POST", "/api/feel/cards", {"remove": cid})
check("Karte weg", st == 200 and j["cards"] == [], j)

st, j = act(action="end")
check("Ende braucht Bestätigung", err(st, j) == (400, "confirmation_required"))
st, j = act(action="end", confirm=True)
check("Ende", st == 200 and j["state"] == "off", j)
check("Roulette wieder frei", call("POST", "/api/roulette/join", {"id": "ddddddd1", "name": "B"})[0] == 200)
call("POST", "/api/roulette/action", {"action": "end", "confirm": True})

print("\nFEHLER:", fails) if fails else print("\nalles ok")
sys.exit(1 if fails else 0)
