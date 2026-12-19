# Vertragstest der API von „Wer würde eher?“ gegen den Emulator (echte web_api.cpp + vote.cpp)
# Aufruf: python3 api_test_vote.py [http://127.0.0.1:8080]  (Emulator frisch starten, kein Spiel aktiv)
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
def act(**b): return call("POST", "/api/vote/action", b)
def get(me=None): return call("GET", "/api/vote" + ("?id=" + me if me else ""))[1]
def wait_state(s, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        j = get()
        if j["state"] == s: return j
        time.sleep(0.05)
    return get()
MIA, TOM, ALI = "aaaaaaa1", "aaaaaaa2", "aaaaaaa3"

st, j = call("GET", "/api/vote")
check("kein Spiel", st == 200 and j["state"] == "off" and j["players"] == [] and j["me"] is None, j)
check("Status-Kurzfassung", call("GET", "/api/status")[1]["vote"]["state"] == "off")
check("GET auf action → 405", call("GET", "/api/vote/action")[0] == 405)
check("Aktion fehlt", err(*act(round=0)) == (400, "invalid_type"))
check("Runde fehlt", err(*act(action="next", q=3)) == (400, "invalid_type"))
check("Frage zu groß", err(*act(action="next", q=5000, round=0)) == (400, "out_of_range"))
check("zu wenige", err(*act(action="next", q=3, round=0)) == (409, "too_few_players"))

# anderes Spiel läuft → kein Beitritt, und umgekehrt
call("POST", "/api/roulette/join", {"id": "bbbbbbb1", "name": "Black"})
check("Roulette blockiert", err(*call("POST", "/api/vote/join", {"id": MIA, "name": "Mia"})) == (409, "other_game"))
call("POST", "/api/roulette/action", {"action": "end", "confirm": True})

st, j = call("POST", "/api/vote/join", {"id": MIA, "name": "Mia"})
check("Beitritt", st == 200 and j["state"] == "lobby" and j["me"]["uid"] == j["players"][0]["uid"], j)
check("Roulette jetzt blockiert", err(*call("POST", "/api/roulette/join", {"id": "bbbbbbb1", "name": "B"})) == (409, "other_game"))
check("Duell jetzt blockiert", err(*call("POST", "/api/duel/action", {"action": "start", "a": "A", "b": "B"})) == (409, "other_game"))
call("POST", "/api/vote/join", {"id": TOM, "name": "Tom"})
call("POST", "/api/vote/join", {"id": ALI, "name": "Ali"})
st, j = call("POST", "/api/vote/join", {"id": "ccccccc1", "name": "Lea", "guest": True})
check("Gast ohne me", st == 200 and j["me"] is None and j["voters"] == 3 and len(j["players"]) == 4, j)
check("keine geheimen IDs in der Liste", all("id" not in p for p in j["players"]))
uid = {p["name"]: p["uid"] for p in j["players"]}

st, j = act(action="next", q=12, round=0)
check("erste Frage", st == 200 and j["state"] == "voting" and j["round"] == 1 and j["q"] == 12, j)
check("Doppeldruck → stale", err(*act(action="next", q=13, round=0)) == (409, "stale"))
check("Gast stimmt nicht", err(*act(action="vote", id="ccccccc1", round=1, **{"for": uid["Mia"]})) == (409, "guest"))
check("Unbekannter stimmt nicht", err(*act(action="vote", id="zzzzzzzz", round=1, **{"for": uid["Mia"]})) == (409, "not_player"))
st, j = act(action="vote", id=MIA, round=1, **{"for": uid["Lea"]})
check("Stimme", st == 200 and j["votes"] == 1 and j["me"]["vote"] == uid["Lea"], j)
check("andere sehen nur, dass Mia gestimmt hat", [p["voted"] for p in get(TOM)["players"]] == [True, False, False, False] and get(TOM)["me"]["vote"] is None)
check("Auflösen mit 1 Stimme", err(*act(action="reveal", round=1)) == (409, "few_votes"))
act(action="vote", id=TOM, round=1, **{"for": uid["Lea"]})
st, j = act(action="vote", id=ALI, round=1, **{"for": uid["Mia"]})
check("alle drin", j["allIn"] and 0 < j["autoInMs"] <= j["autoMs"], j)

# Zug löst auf
call("POST", "/emu/pull?ms=1500")
j = wait_state("reveal", 3)
check("Zug löst auf", j["state"] == "reveal" and j["by"] == "pull", j)
check("Reihenfolge ohne Wähler", sorted(j["order"]) == sorted([uid["Lea"], uid["Lea"], uid["Mia"]]), j)
check("Stimmen je Spieler", {p["name"]: p["tally"] for p in j["players"]} == {"Mia": 1, "Tom": 0, "Ali": 0, "Lea": 2}, j)
check("geheim: kein for", all("for" not in p for p in j["players"]))
check("Ring gehört dem Spiel", call("GET", "/api/status")[1]["led"]["effect"] == "vote")
j = wait_state("result", 15)
lea = [p for p in j["players"] if p["name"] == "Lea"][0]
mia = [p for p in j["players"] if p["name"] == "Mia"][0]
check("Ergebnis", j["state"] == "result" and j["top"] == 2 and lea["wins"] == 1 and mia["sense"] == 1 and mia["streak"] == 1, j)
check("Rückblick", j["history"] == [[12, 3, 2, uid["Lea"]]], j["history"])

# offen auflösen + Einstellungen
check("Einstellungen leer", err(*call("POST", "/api/vote/settings", {})) == (400, "empty_patch"))
check("cats 0", err(*call("POST", "/api/vote/settings", {"cats": 0})) == (400, "out_of_range"))
st, j = call("POST", "/api/vote/settings", {"open": True})
check("offen", st == 200 and j["settings"]["open"] and {p["name"]: p.get("for") for p in j["players"]}["Mia"] == uid["Lea"], j)

# Runde 2: Auto-Auflösung, einstimmig
act(action="next", q=1001, round=1)
for who in (MIA, TOM, ALI): act(action="vote", id=who, round=2, **{"for": uid["Tom"]})
j = wait_state("reveal", 9)
check("Auto-Auflösung", j["by"] == "auto" and j["unanimous"], j)

# eigene Fragen
check("Frage zu kurz", err(*call("POST", "/api/vote/questions", {"add": "ab"})) == (400, "invalid_question"))
st, j = call("POST", "/api/vote/questions", {"add": "eher den Kohleanzünder vergessen"})
check("eigene Frage", st == 200 and len(j["questions"]) == 1 and j["base"] == 1000, j)
st, j = call("POST", "/api/vote/questions", {"remove": j["questions"][0]["id"]})
check("Frage gelöscht", st == 200 and j["questions"] == [], j)

# Entfernen, Ende
wait_state("result", 15)
st, j = act(action="remove", uid=uid["Ali"])
check("Entfernen", st == 200 and len(j["players"]) == 3, j)
check("Ende ohne Bestätigung", err(*act(action="end")) == (400, "confirmation_required"))
st, j = act(action="end", confirm=True)
check("Ende", st == 200 and j["state"] == "off" and j["players"] == [], j)
print("fertig,", fails, "Fehler")
sys.exit(1 if fails else 0)
