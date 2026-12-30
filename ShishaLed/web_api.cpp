#include "web_api.h"

#include <ArduinoJson.h>
#include <WebServer.h>
#include <WiFi.h>

#include "accel_sensor.h"
#include "app_config.h"
#include "web_page.h"

namespace {

constexpr size_t MAX_BODY = 512;

// Die Seite darf nur mit dem Gerät selbst sprechen und nicht in fremde Seiten eingebettet werden.
constexpr const char* PAGE_CSP =
    "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src 'self' data:; "
    "connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'";

WebServer   server(80);
WebContext* ctx = nullptr;
String      apHost;  // eigene Adresse, z. B. "192.168.4.1"

// ---- Antworten ---------------------------------------------------------------

void sendJson(int code, JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.send(code, "application/json; charset=utf-8", out);
}

void sendError(int code, const char* errCode, const char* message, const char* field = nullptr) {
  JsonDocument doc;
  doc["ok"] = false;
  JsonObject e = doc["error"].to<JsonObject>();
  e["code"] = errCode;
  if (field) e["field"] = field;
  e["message"] = message;
  sendJson(code, doc);
}

const char* modeName(Mode m) {
  switch (m) {
    case Mode::Smart: return "smart";
    case Mode::Steady: return "steady";
    case Mode::Effect: return "effect";
    case Mode::Off: return "off";
  }
  return "smart";
}

const char* phaseName(Phase p) {
  switch (p) {
    case Phase::Idle: return "idle";
    case Phase::Pull: return "pull";
    case Phase::Fade: return "fade";
  }
  return "idle";
}

void fillConfig(JsonObject o) {
  const Config& c = ctx->cfg.get();
  o["mode"] = modeName(c.mode);
  o["yellowMs"] = c.yellowMs;
  o["redMs"] = c.redMs;
  o["tailMs"] = c.tailMs;
  o["brightness"] = c.brightness;
  JsonObject sc = o["steadyColor"].to<JsonObject>();
  sc["r"] = c.steadyColor.r;
  sc["g"] = c.steadyColor.g;
  sc["b"] = c.steadyColor.b;
  o["effect"] = ambientName(c.effect);
  o["effectSpeed"] = c.effectSpeed;
  o["diagnostic"] = c.diagnostic;
  o["idleGlow"] = c.idleGlow;
  o["thresholdPct"] = c.thresholdPct;
  o["sensorAxes"] = c.allAxes ? "all" : "vertical";
}

// mg mit zwei Nachkommastellen als JSON-Zahl
void putMg(JsonObject o, const char* key, float v) {
  if (!(v > -1e6f && v < 1e6f)) v = 0;  // auch NaN: „nan“ wäre kein gültiges JSON
  o[key] = serialized(String(v, 2));
}

void fillSensor(JsonObject s, uint32_t now, uint64_t up) {
  const SensorDiag d = ctx->det.diag(now, up);
  const bool acc = accel::present();
  s["type"] = acc ? "lis2dw12" : "sw420";
  s["levelActive"] = d.levelActive;
  s["hasPulse"] = d.hasPulse;
  if (d.hasPulse) s["lastPulseAgoMs"] = d.lastPulseAgoMs; else s["lastPulseAgoMs"] = nullptr;
  s["pulsesInWindow"] = d.pulsesInWindow;
  s["windowMs"] = (uint32_t)app::DIAG_WINDOW_S * 1000;
  s["fault"] = d.fault == SensorFault::StuckActive ? "stuck_active" : "none";
  s["sampleIntervalMs"] = app::SENSOR_EVAL_MS;
  if (accel::chipId()) s["i2cChipId"] = accel::chipId(); else s["i2cChipId"] = nullptr;
  if (!acc) {
    s["accel"] = nullptr;
    return;
  }
  const AccelSnapshot a = accel::snapshot();
  s["levelActive"] = a.st.active && !a.lost;
  if (a.lost) s["fault"] = "sensor_lost";
  JsonObject o = s["accel"].to<JsonObject>();
  o["state"] = a.lost ? "lost" : a.st.calibrating ? "calibrating" : "ready";
  o["address"] = accel::address();
  o["active"] = a.st.active && !a.lost;
  putMg(o, "levelMg", a.st.levelMg);
  putMg(o, "restMg", a.st.restMg);
  putMg(o, "thresholdMg", a.st.thresholdMg);
  putMg(o, "peakMg", a.st.peakMg);
  putMg(o, "noiseMg", a.st.noiseMg);
  o["flat"] = a.st.flat;
  o["rebases"] = a.st.rebases;
  o["i2cErrors"] = a.i2cErrors;
  o["fifoOverruns"] = a.fifoOverruns;
}

// ---- Prüfung der Anfrage (06 §1) ---------------------------------------------

// Schutz gegen DNS-Rebinding: Eine fremde Webseite im Handy-Browser (mobile Daten parallel zum
// Shisha-WLAN) könnte sonst über einen umgebogenen Domainnamen die API lesen und bedienen.
// Darum nur Anfragen annehmen, die an die eigene IP-Adresse gerichtet sind.
bool hostAllowed() {
  String h = server.hostHeader();
  if (h.endsWith(":80")) h.remove(h.length() - 3);
  return h == apHost;
}

// Prüft Adresse und Methode; bei Fehler ist die Antwort bereits gesendet.
bool requireMethod(HTTPMethod m, const char* allow) {
  if (!hostAllowed()) {
    sendError(403, "forbidden_host", "Bitte die Adresse 192.168.4.1 verwenden.");
    return false;
  }
  if (server.method() == m) return true;
  server.sendHeader("Allow", allow);
  sendError(405, "method_not_allowed", "Methode nicht erlaubt.");
  return false;
}

// Liest den JSON-Body in doc; bei Fehler ist die Antwort bereits gesendet.
bool readBody(JsonDocument& doc, const char* allow = "POST") {
  if (!requireMethod(HTTP_POST, allow)) return false;
  const String ct = server.header("Content-Type");
  if (!ct.startsWith("application/json")) {
    sendError(415, "unsupported_media_type", "Content-Type muss application/json sein.");
    return false;
  }
  const String& body = server.arg("plain");
  if (body.length() > MAX_BODY) {
    sendError(413, "payload_too_large", "Anfrage zu groß (max. 512 Byte).");
    return false;
  }
  if (deserializeJson(doc, body) != DeserializationError::Ok || !doc.is<JsonObject>()) {
    sendError(400, "invalid_json", "Ungültiges JSON.");
    return false;
  }
  return true;
}

bool readInt(JsonVariant v, const char* field, int32_t* out) {
  if (!v.is<int32_t>()) {
    sendError(400, "invalid_type", "Ganze Zahl erwartet.", field);
    return false;
  }
  *out = v.as<int32_t>();
  return true;
}

bool readBool(JsonVariant v, const char* field, bool* out) {
  if (!v.is<bool>()) {
    sendError(400, "invalid_type", "true oder false erwartet.", field);
    return false;
  }
  *out = v.as<bool>();
  return true;
}

const char* rangeMessage(ConfigField f) {
  switch (f) {
    case ConfigField::Brightness: return "Helligkeit zwischen 0 und 255 eingeben.";
    case ConfigField::SteadyColor: return "Farbwerte zwischen 0 und 255 eingeben.";
    case ConfigField::YellowMs: return "Zeit bis Gelb: 0,5 bis 30,0 s in Schritten von 0,1 s.";
    case ConfigField::RedMs: return "Zeit bis Rot: 0,6 bis 60,0 s in Schritten von 0,1 s.";
    case ConfigField::TailMs: return "Nachlaufzeit: 0,20 bis 5,00 s in Schritten von 0,05 s.";
    case ConfigField::ThresholdPct: return "Schwelle: 150 bis 4000 % des Ruhepegels in Schritten von 10 %.";
    case ConfigField::EffectSpeed: return "Tempo zwischen 1 und 100 eingeben.";
    default: return "Wert außerhalb des Bereichs.";
  }
}

// ---- Handler -----------------------------------------------------------------

const char* duelStateName(DuelState s) {
  switch (s) {
    case DuelState::Off: return "off";
    case DuelState::Ready: return "ready";
    case DuelState::Pulling: return "pulling";
    case DuelState::Scored: return "scored";
    case DuelState::Over: return "over";
  }
  return "off";
}

const char* voteStateName(VoteState s) {
  switch (s) {
    case VoteState::Off: return "off";
    case VoteState::Lobby: return "lobby";
    case VoteState::Voting: return "voting";
    case VoteState::Reveal: return "reveal";
    case VoteState::Result: return "result";
  }
  return "off";
}

const char* feelStateName(FeelState s) {
  switch (s) {
    case FeelState::Off: return "off";
    case FeelState::Lobby: return "lobby";
    case FeelState::Guess: return "guess";
    case FeelState::Locked: return "locked";
    case FeelState::Reveal: return "reveal";
    case FeelState::Result: return "result";
    case FeelState::Over: return "over";
  }
  return "off";
}

void handleRoot() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  if (server.header("If-None-Match") == WEB_PAGE_ETAG) {
    server.send(304);
    return;
  }
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("Content-Security-Policy", PAGE_CSP);
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("ETag", WEB_PAGE_ETAG);
  server.send_P(200, "text/html; charset=utf-8", (const char*)WEB_PAGE_GZ, WEB_PAGE_GZ_LEN);
}

void handleStatus() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  const uint32_t now = millis();
  const uint64_t up = ctx->up.ms();
  const PullState& ps = ctx->det.state();
  const LedFrame& f = ctx->frame;
  const Config& c = ctx->cfg.get();

  JsonDocument doc;
  doc["ok"] = true;
  doc["uptimeMs"] = up;
  doc["mode"] = modeName(c.mode);
  doc["phase"] = phaseName(f.phase);

  JsonObject pull = doc["pull"].to<JsonObject>();
  pull["active"] = ps.active;
  pull["elapsedMs"] = ps.active ? elapsed(now, ps.startMs) : 0;
  if (ps.active) pull["player"] = ctx->ses.pullName(); else pull["player"] = nullptr;
  pull["seq"] = ps.seq;

  JsonObject led = doc["led"].to<JsonObject>();
  led["r"] = f.color.r;
  led["g"] = f.color.g;
  led["b"] = f.color.b;
  led["brightness"] = c.brightness;
  led["effectiveBrightness"] = f.brightness;
  led["limited"] = f.limited;
  led["on"] = !(f.pixel == Rgb{0, 0, 0});
  led["glow"] = f.glow;
  if (f.glow) led["glowLevel"] = (f.glowQ8 * 10 + 128) / 256 / 10.0;  // Pegel 0 … 24 für die Vorschau
  const Effect fxNow = ctx->fx.current(now);
  led["effect"] = fxNow != Effect::None ? effectName(fxNow) : ctx->duelOnRing ? "duel" : ctx->rouOnRing ? "roulette"
                  : ctx->voteOnRing ? "vote" : ctx->feelOnRing ? "feel" : ctx->ambOnRing ? "ambient" : "none";
  if (ctx->ambOnRing) led["t"] = ctx->amb.time();  // Effektzeit, damit die Vorschau im Takt bleibt

  fillConfig(doc["config"].to<JsonObject>());
  doc["configVersion"] = ctx->cfg.version();

  fillSensor(doc["sensor"].to<JsonObject>(), now, up);

  doc["player"]["current"] = ctx->ses.currentName();

  // Kurzfassung des Roulettes; die Web-App lädt /api/roulette, wenn sich rv ändert
  const Roulette& rou = ctx->rou;
  JsonObject ro = doc["roulette"].to<JsonObject>();
  ro["rv"] = rou.version();
  ro["state"] = rouStateName(rou.state());
  ro["asleep"] = rou.asleep();
  ro["players"] = rou.playerCount();
  ro["seq"] = rou.lastSpin().seq;
  if (rou.winnerIndex() >= 0) ro["winner"] = rou.lastSpin().winner; else ro["winner"] = nullptr;

  // Kurzfassung des Wolken-Duells; die Web-App lädt /api/duel, wenn sich dv ändert
  const Duel& du = ctx->duel;
  JsonObject dk = doc["duel"].to<JsonObject>();
  dk["dv"] = du.version();
  dk["state"] = duelStateName(du.state());
  dk["asleep"] = du.asleep();
  dk["side"] = du.side();

  // Kurzfassung von „Wer würde eher?“; die Web-App lädt /api/vote, wenn sich vv ändert
  const Vote& vo = ctx->vote;
  JsonObject vk = doc["vote"].to<JsonObject>();
  vk["vv"] = vo.version();
  vk["state"] = voteStateName(vo.state());
  vk["asleep"] = vo.asleep();
  vk["players"] = vo.playerCount();
  vk["round"] = vo.round();
  vk["votes"] = vo.votesCast();
  vk["voters"] = vo.voters();

  // Kurzfassung von „Bauchgefühl“; die Web-App lädt /api/feel, wenn sich fv ändert
  const Feel& fe = ctx->feel;
  JsonObject fk = doc["feel"].to<JsonObject>();
  fk["fv"] = fe.version();
  fk["state"] = feelStateName(fe.state());
  fk["asleep"] = fe.asleep();
  fk["players"] = fe.playerCount();
  fk["round"] = fe.round();
  if (fe.seerIndex() >= 0) fk["seer"] = fe.player((uint8_t)fe.seerIndex()).uid; else fk["seer"] = nullptr;

  JsonObject ses = doc["session"].to<JsonObject>();
  ses["pullCount"] = ctx->ses.pullCount();
  ses["lbVersion"] = ctx->ses.lbVersion();
  if (ctx->ses.hasLastPull()) {
    const LeaderboardEntry& e = ctx->ses.lastPull();
    JsonObject lp = ses["lastPull"].to<JsonObject>();
    lp["player"] = e.name;
    lp["durationMs"] = e.durationMs;
    lp["endedAtMs"] = e.endedAtMs;
    lp["truncated"] = e.truncated;
    lp["diagnostic"] = e.diagnostic;
    lp["seq"] = e.seq;
    lp["record"] = ctx->ses.lastPullWasRecord();
  } else {
    ses["lastPull"] = nullptr;
  }

  JsonObject sys = doc["system"].to<JsonObject>();
  sys["deviceName"] = app::DEVICE_NAME;
  sys["fwVersion"] = app::FW_VERSION;
  sys["build"] = __DATE__;
  sys["ssid"] = app::AP_SSID;
  sys["ip"] = WiFi.softAPIP().toString();
  sys["ledCount"] = app::LED_COUNT;
  sys["fadeMs"] = app::FADE_MS;
  sys["clients"] = WiFi.softAPgetStationNum();

  sendJson(200, doc);
}

// Schlanker Live-Zustand für das Minispiel: wird alle ~80 ms abgefragt, darum nur das Nötigste.
// "active" ist der rohe Blubber-Zustand ohne Nachlaufzeit, damit der Vogel beim Aufhören sofort sinkt.
void handleLive() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  const uint32_t now = millis();
  JsonDocument doc;
  doc["ok"] = true;
  if (accel::present()) {
    const AccelSnapshot a = accel::snapshot();
    doc["active"] = a.st.active && !a.lost;
    if (!a.lost && a.st.thresholdMg > 0) {
      float r = a.st.levelMg / a.st.thresholdMg;  // 1,0 = genau auf der Schwelle
      if (!(r >= 0 && r < 1000)) r = 0;            // auch NaN
      doc["level"] = serialized(String(r, 2));
    } else {
      doc["level"] = nullptr;
    }
  } else {
    doc["active"] = ctx->det.diag(now, ctx->up.ms()).levelActive;
    doc["level"] = nullptr;
  }
  doc["pull"] = ctx->det.state().active;
  doc["seq"] = ctx->det.state().seq;
  sendJson(200, doc);
}

void handleLeaderboard() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  JsonDocument doc;
  doc["ok"] = true;
  doc["lbVersion"] = ctx->ses.lbVersion();
  doc["uptimeMs"] = ctx->up.ms();
  doc["pullCount"] = ctx->ses.pullCount();
  JsonArray arr = doc["entries"].to<JsonArray>();
  for (uint8_t i = 0; i < ctx->ses.entryCount(); i++) {
    const LeaderboardEntry& e = ctx->ses.entry(i);
    JsonObject o = arr.add<JsonObject>();
    o["rank"] = i + 1;
    o["player"] = e.name;
    o["durationMs"] = e.durationMs;
    o["endedAtMs"] = e.endedAtMs;
    o["truncated"] = e.truncated;
  }
  // Verlauf der letzten Züge (ältester zuerst) und Summe für den Durchschnitt
  doc["totalMs"] = ctx->ses.totalMs();
  JsonArray rec = doc["recent"].to<JsonArray>();
  for (uint8_t i = 0; i < ctx->ses.recentCount(); i++) {
    const LeaderboardEntry& e = ctx->ses.recent(i);
    JsonObject o = rec.add<JsonObject>();
    o["player"] = e.name;
    o["durationMs"] = e.durationMs;
    o["endedAtMs"] = e.endedAtMs;
    o["truncated"] = e.truncated;
  }
  sendJson(200, doc);
}

void sendConfig() {
  JsonDocument doc;
  doc["ok"] = true;
  doc["configVersion"] = ctx->cfg.version();
  fillConfig(doc["config"].to<JsonObject>());
  sendJson(200, doc);
}

void handleConfig() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  JsonObject obj = doc.as<JsonObject>();

  if (!obj["reset"].isNull()) {
    if (obj.size() != 1) {
      return sendError(400, "validation_failed", "„reset“ darf nicht mit anderen Feldern kombiniert werden.", "reset");
    }
    const char* r = obj["reset"].is<const char*>() ? obj["reset"].as<const char*>() : "";
    if (!strcmp(r, "lighting")) ctx->cfg.reset(ResetScope::Lighting);
    else if (!strcmp(r, "gradient")) ctx->cfg.reset(ResetScope::Gradient);
    else if (!strcmp(r, "sensor")) ctx->cfg.reset(ResetScope::Sensor);
    else if (!strcmp(r, "all")) ctx->cfg.reset(ResetScope::All);
    else return sendError(400, "out_of_range", "Unbekannter Bereich für „reset“.", "reset");
    return sendConfig();
  }

  ConfigPatch p;
  for (JsonPair kv : obj) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "mode")) {
      const char* m = v.is<const char*>() ? v.as<const char*>() : nullptr;
      if (!m) return sendError(400, "invalid_type", "Text erwartet.", "mode");
      p.hasMode = true;
      if (!strcmp(m, "smart")) p.mode = Mode::Smart;
      else if (!strcmp(m, "steady")) p.mode = Mode::Steady;
      else if (!strcmp(m, "effect")) p.mode = Mode::Effect;
      else if (!strcmp(m, "off")) p.mode = Mode::Off;
      else return sendError(400, "out_of_range", "Modus muss smart, steady, effect oder off sein.", "mode");
    } else if (!strcmp(k, "effect")) {
      const char* e = v.is<const char*>() ? v.as<const char*>() : nullptr;
      if (!e) return sendError(400, "invalid_type", "Text erwartet.", k);
      if (!ambientFromName(e, &p.effect)) return sendError(400, "out_of_range", "Unbekannter Effekt.", k);
      p.hasEffect = true;
    } else if (!strcmp(k, "effectSpeed")) {
      if (!readInt(v, k, &p.effectSpeed)) return;
      p.hasEffectSpeed = true;
    } else if (!strcmp(k, "brightness")) {
      if (!readInt(v, k, &p.brightness)) return;
      p.hasBrightness = true;
    } else if (!strcmp(k, "steadyColor")) {
      if (!v.is<JsonObject>()) return sendError(400, "invalid_type", "Objekt {r,g,b} erwartet.", k);
      JsonObject c = v.as<JsonObject>();
      if (c.size() != 3 || !c["r"].is<int32_t>() || !c["g"].is<int32_t>() || !c["b"].is<int32_t>()) {
        return sendError(400, "invalid_type", "Objekt {r,g,b} mit ganzen Zahlen erwartet.", k);
      }
      p.steadyR = c["r"].as<int32_t>();
      p.steadyG = c["g"].as<int32_t>();
      p.steadyB = c["b"].as<int32_t>();
      p.hasSteadyColor = true;
    } else if (!strcmp(k, "yellowMs")) {
      if (!readInt(v, k, &p.yellowMs)) return;
      p.hasYellowMs = true;
    } else if (!strcmp(k, "redMs")) {
      if (!readInt(v, k, &p.redMs)) return;
      p.hasRedMs = true;
    } else if (!strcmp(k, "tailMs")) {
      if (!readInt(v, k, &p.tailMs)) return;
      p.hasTailMs = true;
    } else if (!strcmp(k, "diagnostic")) {
      if (!readBool(v, k, &p.diagnostic)) return;
      p.hasDiagnostic = true;
    } else if (!strcmp(k, "idleGlow")) {
      if (!readBool(v, k, &p.idleGlow)) return;
      p.hasIdleGlow = true;
    } else if (!strcmp(k, "thresholdPct")) {
      if (!readInt(v, k, &p.thresholdPct)) return;
      p.hasThresholdPct = true;
    } else if (!strcmp(k, "sensorAxes")) {
      const char* a = v.is<const char*>() ? v.as<const char*>() : nullptr;
      if (!a) return sendError(400, "invalid_type", "Text erwartet.", k);
      if (!strcmp(a, "vertical")) p.allAxes = false;
      else if (!strcmp(a, "all")) p.allAxes = true;
      else return sendError(400, "out_of_range", "Achsen müssen vertical oder all sein.", k);
      p.hasAllAxes = true;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }

  const ApplyResult res = ctx->cfg.apply(p);
  switch (res.error) {
    case ConfigError::None: return sendConfig();
    case ConfigError::EmptyPatch: return sendError(400, "empty_patch", "Keine änderbaren Felder übergeben.");
    case ConfigError::OutOfRange:
      return sendError(400, "out_of_range", rangeMessage(res.field), configFieldName(res.field));
    case ConfigError::ValidationFailed:
      return sendError(400, "validation_failed", "Rot muss mindestens 0,1 s nach Gelb erreicht werden.",
                       configFieldName(res.field));
  }
}

void handleName() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  JsonObject obj = doc.as<JsonObject>();
  for (JsonPair kv : obj) {
    if (strcmp(kv.key().c_str(), "name")) return sendError(400, "unknown_field", "Unbekanntes Feld.", kv.key().c_str());
  }
  JsonVariant v = obj["name"];
  const char* s = "";
  size_t len = 0;
  if (!v.isNull()) {
    if (!v.is<const char*>()) return sendError(400, "invalid_type", "Text erwartet.", "name");
    JsonString js = v.as<JsonString>();
    s = js.c_str();
    len = js.size();
  }
  const utf8::NameResult r = ctx->ses.setName(s, len);
  if (r == utf8::NameResult::Invalid) {
    return sendError(400, "invalid_name", "Maximal 24 Zeichen, keine Steuerzeichen.", "name");
  }
  JsonDocument out;
  out["ok"] = true;
  out["player"] = ctx->ses.currentName();
  out["normalized"] = r == utf8::NameResult::Normalized;
  out["appliesFromNextPull"] = ctx->det.state().active;
  sendJson(200, out);
}

// Ruhe neu messen (nur LIS2DW12). Leerer JSON-Body {} wie bei den anderen POSTs, damit
// fremde Webseiten die Aktion nicht per einfachem Formular auslösen können (06 §1).
void handleCalibrate() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  JsonObject obj = doc.as<JsonObject>();
  for (JsonPair kv : obj) return sendError(400, "unknown_field", "Unbekanntes Feld.", kv.key().c_str());
  if (!accel::present()) {
    return sendError(409, "not_available", "Nur mit Beschleunigungssensor LIS2DW12 möglich.");
  }
  accel::recalibrate();
  JsonDocument out;
  out["ok"] = true;
  out["calibrationMs"] = (uint32_t)app::ACCEL_CALIB_WINDOWS * app::ACCEL_WIN_MS;
  sendJson(200, out);
}

void handleLeaderboardReset() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  JsonObject obj = doc.as<JsonObject>();
  if (!(obj["confirm"].is<bool>() && obj["confirm"].as<bool>()) || obj.size() != 1) {
    return sendError(400, "confirmation_required", "Bestätigung fehlt ({\"confirm\": true}).", "confirm");
  }
  ctx->ses.resetLeaderboard();
  JsonDocument out;
  out["ok"] = true;
  out["lbVersion"] = ctx->ses.lbVersion();
  out["pullCount"] = ctx->ses.pullCount();
  sendJson(200, out);
}

// ---- Shisha-Roulette (ab FW 0.7.0) --------------------------------------------

void sendRouError(RouErr e, const char* field = nullptr) {
  switch (e) {
    case RouErr::InvalidId: return sendError(400, "invalid_id", "Ungültige Spieler-ID.", "id");
    case RouErr::InvalidName:
      return sendError(400, "invalid_name", "Bitte einen Namen mit 1 bis 24 Zeichen eingeben, ohne Steuerzeichen.",
                       "name");
    case RouErr::NameTaken: return sendError(409, "name_taken", "Diesen Namen hat schon jemand in der Runde.", "name");
    case RouErr::Full: return sendError(409, "full", "Schon 8 Spieler – mehr Farben hat der Ring nicht.");
    case RouErr::ColorTaken: return sendError(409, "color_taken", "Die Farbe hat schon jemand.", "color");
    case RouErr::OutOfRange: return sendError(400, "out_of_range", "Wert außerhalb des Bereichs.", field);
    case RouErr::Busy: return sendError(409, "busy", "Das Rad dreht gerade – gleich noch mal versuchen.");
    case RouErr::TooFew: return sendError(409, "too_few_players", "Zum Drehen braucht es mindestens 2 Spieler.");
    case RouErr::RoundOpen: return sendError(409, "round_open", "Erst die Aufgabe abschließen: Erledigt oder Joker.");
    case RouErr::Stale: return sendError(409, "stale", "Die Runde ist schon weiter.");
    case RouErr::NoJokers: return sendError(409, "no_jokers", "Keine Joker mehr übrig.");
    case RouErr::InvalidCard:
      return sendError(400, "invalid_card", "Karte: 3 bis 100 Zeichen, ohne Zeilenumbrüche.", "add");
    case RouErr::CardsFull: return sendError(409, "cards_full", "Schon 20 eigene Karten. Erst eine löschen.");
    case RouErr::EmptyPatch: return sendError(400, "empty_patch", "Keine änderbaren Felder übergeben.");
    case RouErr::None: break;
  }
  sendError(500, "internal_error", "Unerwarteter Zustand.");
}

// Liest einen Text; bei Fehler ist die Antwort bereits gesendet.
bool readStr(JsonVariant v, const char* field, const char** out, size_t* len) {
  if (!v.is<const char*>()) {
    sendError(400, "invalid_type", "Text erwartet.", field);
    return false;
  }
  JsonString js = v.as<JsonString>();
  *out = js.c_str();
  *len = js.size();
  return true;
}

void fillRoulette(JsonObject o, uint32_t now) {
  const Roulette& r = ctx->rou;
  o["rv"] = r.version();
  o["state"] = rouStateName(r.state());
  o["asleep"] = r.asleep();
  o["sleepInMs"] = r.sleepInMs(now);
  o["maxPlayers"] = app::ROU_MAX_PLAYERS;
  JsonArray ps = o["players"].to<JsonArray>();
  for (uint8_t i = 0; i < r.playerCount(); i++) {
    const RouPlayer& p = r.player(i);
    uint8_t first, count;
    r.segment(i, &first, &count);
    JsonObject j = ps.add<JsonObject>();
    j["id"] = p.id;
    j["name"] = p.name;
    j["color"] = p.color;
    j["guest"] = p.guest;
    j["picks"] = p.picks;
    j["done"] = p.done;
    j["jokersUsed"] = p.jokersUsed;
    j["first"] = first;
    j["count"] = count;
  }
  const RouSpin& s = r.lastSpin();
  if (s.seq) {
    JsonObject sp = o["spin"].to<JsonObject>();
    sp["seq"] = s.seq;
    sp["by"] = s.by == RouBy::Pull ? "pull" : "button";
    sp["elapsedMs"] = r.spinElapsed(now);
    sp["durationMs"] = s.durationMs;
    sp["fromLed"] = s.fromLed;
    sp["toLed"] = s.toLed;
    sp["turns"] = s.turns;
    sp["winner"] = s.winner;
  } else {
    o["spin"] = nullptr;
  }
  o["resultMs"] = r.resultElapsed(now);
  o["ballLed"] = r.ballLed();
  JsonObject cd = o["card"].to<JsonObject>();
  cd["no"] = r.cardNo();
  cd["seed"] = r.deckSeed();
  JsonObject st = o["settings"].to<JsonObject>();
  st["pullSpin"] = r.settings().pullSpin;
  st["fair"] = r.settings().fair;
  st["jokers"] = r.settings().jokers;
  st["cats"] = r.settings().cats;
  o["cv"] = r.cardsVersion();
  o["cardCount"] = r.cardCount();
}

void sendRoulette() {
  JsonDocument doc;
  doc["ok"] = true;
  fillRoulette(doc.as<JsonObject>(), millis());
  sendJson(200, doc);
}

void sendRouletteCards() {
  const Roulette& r = ctx->rou;
  JsonDocument doc;
  doc["ok"] = true;
  doc["cv"] = r.cardsVersion();
  doc["max"] = app::ROU_MAX_CARDS;
  JsonArray arr = doc["cards"].to<JsonArray>();
  for (uint8_t i = 0; i < r.cardCount(); i++) {
    JsonObject c = arr.add<JsonObject>();
    c["id"] = r.card(i).id;
    c["text"] = r.card(i).text;
  }
  sendJson(200, doc);
}

void handleRoulette() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  sendRoulette();
}

// Beitreten oder eigenen Namen/Farbe ändern: {"id": "k3j9x0ab", "name": "Mia", "guest": false, "color": 5}
void handleRouletteJoin() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char* id = nullptr;
  const char* name = nullptr;
  size_t idLen = 0, nameLen = 0;
  bool guest = false;
  int32_t color = -1;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "id")) {
      if (!readStr(v, k, &id, &idLen)) return;
    } else if (!strcmp(k, "name")) {
      if (!readStr(v, k, &name, &nameLen)) return;
    } else if (!strcmp(k, "guest")) {
      if (!readBool(v, k, &guest)) return;
    } else if (!strcmp(k, "color")) {
      if (!readInt(v, k, &color)) return;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  if (!id) return sendError(400, "invalid_id", "Spieler-ID fehlt.", "id");
  if (!name) return sendError(400, "invalid_name", "Name fehlt.", "name");
  if (ctx->duel.state() != DuelState::Off && ctx->rou.state() == RouState::Off) {
    return sendError(409, "other_game", "Gerade läuft ein Wolken-Duell. Erst das Duell beenden.");
  }
  if (ctx->vote.state() != VoteState::Off && ctx->rou.state() == RouState::Off) {
    return sendError(409, "other_game", "Gerade läuft „Wer würde eher?“. Erst dieses Spiel beenden.");
  }
  if (ctx->feel.state() != FeelState::Off && ctx->rou.state() == RouState::Off) {
    return sendError(409, "other_game", "Gerade läuft „Bauchgefühl“. Erst dieses Spiel beenden.");
  }
  const RouErr e = ctx->rou.join(millis(), id, idLen, name, nameLen, guest, color);
  if (e != RouErr::None) return sendRouError(e, "color");
  sendRoulette();
}

// Spieler entfernen (sich selbst oder jemand anderen): {"id": "k3j9x0ab"}
void handleRouletteLeave() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char* id = nullptr;
  size_t idLen = 0;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    if (strcmp(k, "id")) return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    if (!readStr(kv.value(), k, &id, &idLen)) return;
  }
  if (!id) return sendError(400, "invalid_id", "Spieler-ID fehlt.", "id");
  const RouErr e = ctx->rou.leave(millis(), id, idLen);
  if (e != RouErr::None) return sendRouError(e);
  sendRoulette();
}

// {"action": "spin" | "done" | "joker" | "wake" | "end", "seq": 5, "confirm": true}
void handleRouletteAction() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char* action = nullptr;
  size_t actionLen = 0;
  bool hasSeq = false, confirm = false;
  uint32_t seq = 0;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "action")) {
      if (!readStr(v, k, &action, &actionLen)) return;
    } else if (!strcmp(k, "seq")) {
      if (!v.is<uint32_t>()) return sendError(400, "invalid_type", "Ganze Zahl ≥ 0 erwartet.", k);
      seq = v.as<uint32_t>();
      hasSeq = true;
    } else if (!strcmp(k, "confirm")) {
      if (!readBool(v, k, &confirm)) return;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  if (!action) return sendError(400, "invalid_type", "Aktion fehlt.", "action");
  const uint32_t now = millis();
  Roulette& r = ctx->rou;
  RouErr e = RouErr::None;
  if (!strcmp(action, "spin")) {
    e = r.spin(now, RouBy::Button);
  } else if (!strcmp(action, "done") || !strcmp(action, "joker")) {
    if (!hasSeq) return sendError(400, "invalid_type", "Rundennummer „seq“ fehlt.", "seq");
    e = action[0] == 'd' ? r.done(now, seq) : r.joker(now, seq);
  } else if (!strcmp(action, "wake")) {
    r.wake(now);
  } else if (!strcmp(action, "end")) {
    if (!confirm) return sendError(400, "confirmation_required", "Bestätigung fehlt ({\"confirm\": true}).", "confirm");
    r.end();
  } else {
    return sendError(400, "out_of_range", "Unbekannte Aktion.", "action");
  }
  if (e != RouErr::None) return sendRouError(e);
  sendRoulette();
}

// Teil-Update: {"pullSpin": true, "fair": true, "jokers": 1, "cats": 127}
void handleRouletteSettings() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  RouSettingsPatch p;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "pullSpin")) {
      if (!readBool(v, k, &p.pullSpin)) return;
      p.hasPullSpin = true;
    } else if (!strcmp(k, "fair")) {
      if (!readBool(v, k, &p.fair)) return;
      p.hasFair = true;
    } else if (!strcmp(k, "jokers")) {
      if (!readInt(v, k, &p.jokers)) return;
      p.hasJokers = true;
    } else if (!strcmp(k, "cats")) {
      if (!readInt(v, k, &p.cats)) return;
      p.hasCats = true;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  const RouErr e = ctx->rou.applySettings(millis(), p);
  if (e == RouErr::OutOfRange) {
    const bool jokerBad = p.hasJokers && (p.jokers < 0 || p.jokers > app::ROU_MAX_JOKERS);
    return sendError(400, "out_of_range", jokerBad ? "Joker: 0 bis 3." : "Mindestens eine Kartenkategorie.",
                     jokerBad ? "jokers" : "cats");
  }
  if (e != RouErr::None) return sendRouError(e);
  sendRoulette();
}

// GET: Liste der eigenen Karten. POST {"add": "Text"} oder {"remove": 3}.
void handleRouletteCards() {
  if (server.method() == HTTP_GET) {
    if (!requireMethod(HTTP_GET, "GET, POST")) return;
    return sendRouletteCards();
  }
  JsonDocument doc;
  if (!readBody(doc, "GET, POST")) return;
  JsonObject obj = doc.as<JsonObject>();
  if (obj.size() != 1) return sendError(400, "validation_failed", "Genau eines von „add“ oder „remove“ angeben.");
  JsonPair kv = *obj.begin();
  const char* k = kv.key().c_str();
  JsonVariant v = kv.value();
  if (!strcmp(k, "add")) {
    const char* text = nullptr;
    size_t len = 0;
    if (!readStr(v, k, &text, &len)) return;
    const RouErr e = ctx->rou.addCard(millis(), text, len);
    if (e != RouErr::None) return sendRouError(e);
  } else if (!strcmp(k, "remove")) {
    if (!v.is<uint16_t>()) return sendError(400, "invalid_type", "Karten-ID erwartet.", k);
    ctx->rou.removeCard(millis(), v.as<uint16_t>());
  } else {
    return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
  }
  sendRouletteCards();
}

// ---- Wolken-Duell (ab FW 0.8.0) -----------------------------------------------

void sendDuel() {
  const Duel& d = ctx->duel;
  const uint32_t now = millis();
  JsonDocument doc;
  doc["ok"] = true;
  doc["dv"] = d.version();
  doc["state"] = duelStateName(d.state());
  doc["asleep"] = d.asleep();
  doc["sleepInMs"] = d.sleepInMs(now);
  doc["stateMs"] = d.stateElapsed(now);
  doc["pullMs"] = d.pullElapsed(now);
  doc["rounds"] = d.rounds();
  doc["round"] = d.round();
  doc["side"] = d.side();
  doc["targetMs"] = d.targetMs();
  doc["showMs"] = app::DUEL_SHOW_MS;
  doc["scoreMs"] = app::DUEL_SCORE_MS;
  doc["pos"] = d.pos();
  doc["win"] = app::DUEL_WIN_STEPS;
  if (d.state() == DuelState::Over) doc["winner"] = d.winner(); else doc["winner"] = nullptr;
  JsonArray ps = doc["players"].to<JsonArray>();
  for (uint8_t i = 0; i < 2 && d.state() != DuelState::Off; i++) {
    JsonObject p = ps.add<JsonObject>();
    p["name"] = d.player(i).name;
    p["color"] = d.player(i).color;
    p["points"] = d.player(i).points;
    p["hits"] = d.player(i).hits;
  }
  // Züge kompakt: [Seite, Runde, Ziel ms, gezogen ms, Punkte]
  JsonArray ts = doc["turns"].to<JsonArray>();
  for (uint8_t i = 0; i < d.turnCount(); i++) {
    const DuelTurn& t = d.turn(i);
    JsonArray a = ts.add<JsonArray>();
    a.add(t.side);
    a.add(t.round);
    a.add(t.targetMs);
    a.add(t.ms);
    a.add(t.points);
  }
  sendJson(200, doc);
}

void sendDuelError(DuelErr e) {
  switch (e) {
    case DuelErr::InvalidName: return sendError(400, "invalid_name", "Namen: 1 bis 24 Zeichen, keine Steuerzeichen.", "name");
    case DuelErr::NameTaken: return sendError(409, "name_taken", "Die beiden brauchen verschiedene Namen.", "name");
    case DuelErr::ColorTaken: return sendError(409, "color_taken", "Die beiden brauchen verschiedene Farben.", "color");
    case DuelErr::OutOfRange: return sendError(400, "out_of_range", "Runden 3 bis 7, Farben 0 bis 7.");
    case DuelErr::NotOver: return sendError(409, "not_over", "Das Duell läuft noch.");
    case DuelErr::NotOff: return sendError(409, "no_duel", "Kein Duell gestartet.");
    case DuelErr::Stale: return sendError(409, "stale", "Das Duell ist schon weiter.");
    case DuelErr::None: break;
  }
  sendError(500, "internal_error", "Unerwarteter Zustand.");
}

void handleDuel() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  sendDuel();
}

// {"action": "start", "a": "Mia", "b": "Tom", "colorA": 0, "colorB": 5, "rounds": 5}
// {"action": "rematch" | "redo" (mit "turn") | "wake" | "end" (mit "confirm": true)}
void handleDuelAction() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *action = nullptr, *a = nullptr, *b = nullptr;
  size_t actionLen = 0, aLen = 0, bLen = 0;
  int32_t colorA = -1, colorB = -1, rounds = app::DUEL_DEFAULT_ROUNDS;
  bool confirm = false, hasTurn = false;
  uint32_t turn = 0;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "action")) {
      if (!readStr(v, k, &action, &actionLen)) return;
    } else if (!strcmp(k, "a")) {
      if (!readStr(v, k, &a, &aLen)) return;
    } else if (!strcmp(k, "b")) {
      if (!readStr(v, k, &b, &bLen)) return;
    } else if (!strcmp(k, "colorA")) {
      if (!readInt(v, k, &colorA)) return;
    } else if (!strcmp(k, "colorB")) {
      if (!readInt(v, k, &colorB)) return;
    } else if (!strcmp(k, "rounds")) {
      if (!readInt(v, k, &rounds)) return;
    } else if (!strcmp(k, "turn")) {
      if (!v.is<uint32_t>()) return sendError(400, "invalid_type", "Ganze Zahl ≥ 0 erwartet.", k);
      turn = v.as<uint32_t>();
      hasTurn = true;
    } else if (!strcmp(k, "confirm")) {
      if (!readBool(v, k, &confirm)) return;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  if (!action) return sendError(400, "invalid_type", "Aktion fehlt.", "action");
  const uint32_t now = millis();
  Duel& d = ctx->duel;
  DuelErr e = DuelErr::None;
  if (!strcmp(action, "start")) {
    if (!a || !b) return sendError(400, "invalid_name", "Beide Namen angeben („a“ und „b“).", "name");
    if (ctx->rou.state() != RouState::Off) {
      return sendError(409, "other_game", "Gerade läuft das Shisha-Roulette. Erst das Roulette beenden.");
    }
    if (ctx->vote.state() != VoteState::Off) {
      return sendError(409, "other_game", "Gerade läuft „Wer würde eher?“. Erst dieses Spiel beenden.");
    }
    if (ctx->feel.state() != FeelState::Off) {
      return sendError(409, "other_game", "Gerade läuft „Bauchgefühl“. Erst dieses Spiel beenden.");
    }
    e = d.start(now, a, aLen, b, bLen, colorA, colorB, rounds);
  } else if (!strcmp(action, "rematch")) {
    e = d.rematch(now);
  } else if (!strcmp(action, "redo")) {
    if (!hasTurn) return sendError(400, "invalid_type", "Zugnummer „turn“ fehlt.", "turn");
    e = d.redo(now, turn);
  } else if (!strcmp(action, "wake")) {
    d.wake(now);
  } else if (!strcmp(action, "end")) {
    if (!confirm) return sendError(400, "confirmation_required", "Bestätigung fehlt ({\"confirm\": true}).", "confirm");
    d.end();
  } else {
    return sendError(400, "out_of_range", "Unbekannte Aktion.", "action");
  }
  if (e != DuelErr::None) return sendDuelError(e);
  sendDuel();
}

// ---- Wer würde eher? (ab FW 0.9.0) --------------------------------------------

void sendVoteError(VoteErr e, const char* field = nullptr) {
  switch (e) {
    case VoteErr::InvalidId: return sendError(400, "invalid_id", "Ungültige Spieler-ID.", "id");
    case VoteErr::InvalidName:
      return sendError(400, "invalid_name", "Bitte einen Namen mit 1 bis 24 Zeichen eingeben, ohne Steuerzeichen.",
                       "name");
    case VoteErr::NameTaken: return sendError(409, "name_taken", "Diesen Namen hat schon jemand in der Runde.", "name");
    case VoteErr::Full: return sendError(409, "full", "Schon 8 Spieler – mehr Farben hat der Ring nicht.");
    case VoteErr::ColorTaken: return sendError(409, "color_taken", "Die Farbe hat schon jemand.", "color");
    case VoteErr::OutOfRange: return sendError(400, "out_of_range", "Wert außerhalb des Bereichs.", field);
    case VoteErr::Busy: return sendError(409, "busy", "Die Auflösung läuft gerade – gleich noch mal versuchen.");
    case VoteErr::TooFew:
      return sendError(409, "too_few_players", "Es braucht mindestens 3 Spieler, davon 2 mit eigenem Handy.");
    case VoteErr::NotPlayer: return sendError(409, "not_player", "Erst mitspielen, dann abstimmen.");
    case VoteErr::Guest: return sendError(409, "guest", "Spieler ohne Handy stimmen nicht ab.");
    case VoteErr::NotVoting: return sendError(409, "not_voting", "Gerade ist keine Frage offen.");
    case VoteErr::FewVotes: return sendError(409, "few_votes", "Zum Auflösen braucht es mindestens 2 Stimmen.");
    case VoteErr::Stale: return sendError(409, "stale", "Die Runde ist schon weiter.");
    case VoteErr::InvalidQuestion:
      return sendError(400, "invalid_question", "Frage: 3 bis 100 Zeichen, ohne Zeilenumbrüche.", field ? field : "add");
    case VoteErr::QuestionsFull: return sendError(409, "questions_full", "Schon 15 eigene Fragen. Erst eine löschen.");
    case VoteErr::EmptyPatch: return sendError(400, "empty_patch", "Keine änderbaren Felder übergeben.");
    case VoteErr::None: break;
  }
  sendError(500, "internal_error", "Unerwarteter Zustand.");
}

const char* voteByName(VoteBy b) { return b == VoteBy::Pull ? "pull" : b == VoteBy::Auto ? "auto" : "button"; }

// Voller Zustand. me = geheime ID des fragenden Handys (aus ?id=…): nur dafür die eigene Stimme.
// Wer wen gewählt hat, steht nie drin, außer nach der Auflösung mit „offen auflösen“.
void sendVote(const char* me) {
  const Vote& v = ctx->vote;
  const uint32_t now = millis();
  const VoteState st = v.state();
  const bool shown = st == VoteState::Reveal || st == VoteState::Result;
  JsonDocument doc;
  doc["ok"] = true;
  doc["vv"] = v.version();
  doc["state"] = voteStateName(st);
  doc["asleep"] = v.asleep();
  doc["sleepInMs"] = v.sleepInMs(now);
  doc["stateMs"] = v.stateElapsed(now);
  doc["round"] = v.round();
  doc["q"] = v.question();
  doc["maxPlayers"] = app::VOTE_MAX_PLAYERS;
  doc["voters"] = v.voters();
  doc["votes"] = v.votesCast();
  doc["allIn"] = v.allIn();
  doc["autoInMs"] = v.autoInMs(now);
  doc["autoMs"] = app::VOTE_AUTO_MS;
  doc["leadMs"] = app::VOTE_LEAD_MS;
  doc["stepMs"] = app::VOTE_STEP_MS;
  doc["finaleMs"] = app::VOTE_FINALE_MS;
  doc["by"] = voteByName(v.revealBy());
  doc["top"] = shown ? v.top() : 0;
  doc["unanimous"] = shown && v.unanimous();
  doc["unanimousCount"] = v.unanimousCount();
  const int mi = me ? v.findById(me) : -1;
  if (mi >= 0) {
    JsonObject m = doc["me"].to<JsonObject>();
    m["uid"] = v.player(mi).uid;
    const int8_t mv = v.player(mi).vote;
    if (mv >= 0) m["vote"] = v.player(mv).uid; else m["vote"] = nullptr;
  } else {
    doc["me"] = nullptr;
  }
  JsonArray ps = doc["players"].to<JsonArray>();
  for (uint8_t i = 0; i < v.playerCount(); i++) {
    const VotePlayer& p = v.player(i);
    uint8_t first, count;
    v.segment(i, &first, &count);
    JsonObject j = ps.add<JsonObject>();
    j["uid"] = p.uid;
    j["name"] = p.name;
    j["color"] = p.color;
    j["guest"] = p.guest;
    j["voted"] = p.vote >= 0;
    j["first"] = first;
    j["count"] = count;
    j["wins"] = p.wins;
    j["sense"] = p.sense;
    j["streak"] = p.streak;
    j["best"] = p.best;
    j["tally"] = shown ? v.tally(i) : 0;
    if (st == VoteState::Result && v.settings().open && p.vote >= 0) j["for"] = v.player(p.vote).uid;
  }
  JsonArray ord = doc["order"].to<JsonArray>();
  for (uint8_t k = 0; shown && k < v.orderLen(); k++) ord.add(v.player(v.order(k)).uid);
  // Rückblick kompakt: [Frage, Stimmen, Stimmen der Sieger, uid…]
  JsonArray hs = doc["history"].to<JsonArray>();
  for (uint8_t i = 0; i < v.historyLen(); i++) {
    const VoteRound& r = v.history(i);
    JsonArray a = hs.add<JsonArray>();
    a.add(r.q);
    a.add(r.votes);
    a.add(r.top);
    for (uint8_t w = 0; w < 3 && r.win[w]; w++) a.add(r.win[w]);
  }
  JsonObject se = doc["settings"].to<JsonObject>();
  se["pullReveal"] = v.settings().pullReveal;
  se["open"] = v.settings().open;
  se["cats"] = v.settings().cats;
  doc["qv"] = v.questionsVersion();
  doc["qCount"] = v.questionCount();
  sendJson(200, doc);
}

void sendVoteQuestions() {
  const Vote& v = ctx->vote;
  JsonDocument doc;
  doc["ok"] = true;
  doc["qv"] = v.questionsVersion();
  doc["max"] = app::VOTE_MAX_QUESTIONS;
  doc["base"] = app::VOTE_OWN_BASE;
  JsonArray arr = doc["questions"].to<JsonArray>();
  for (uint8_t i = 0; i < v.questionCount(); i++) {
    JsonObject c = arr.add<JsonObject>();
    c["id"] = v.ownQuestion(i).id;
    c["text"] = v.ownQuestion(i).text;
  }
  sendJson(200, doc);
}

// Geheime ID aus einem Text; nullptr, wenn nicht 8 Zeichen
const char* voteMeId(const char* id, size_t len, char* buf) {
  if (!id || len != app::ROU_ID_LEN) return nullptr;
  memcpy(buf, id, len);
  buf[len] = '\0';
  return buf;
}

void handleVote() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  const String id = server.arg("id");
  char buf[app::ROU_ID_LEN + 1];
  sendVote(voteMeId(id.c_str(), id.length(), buf));
}

// {"id": "k3j9x0ab", "name": "Mia", "guest": false, "color": 5}
void handleVoteJoin() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *id = nullptr, *name = nullptr;
  size_t idLen = 0, nameLen = 0;
  bool guest = false;
  int32_t color = -1;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "id")) {
      if (!readStr(v, k, &id, &idLen)) return;
    } else if (!strcmp(k, "name")) {
      if (!readStr(v, k, &name, &nameLen)) return;
    } else if (!strcmp(k, "guest")) {
      if (!readBool(v, k, &guest)) return;
    } else if (!strcmp(k, "color")) {
      if (!readInt(v, k, &color)) return;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  if (!id) return sendError(400, "invalid_id", "Spieler-ID fehlt.", "id");
  if (!name) return sendError(400, "invalid_name", "Name fehlt.", "name");
  if (ctx->vote.state() == VoteState::Off) {
    if (ctx->rou.state() != RouState::Off) {
      return sendError(409, "other_game", "Gerade läuft das Shisha-Roulette. Erst das Roulette beenden.");
    }
    if (ctx->duel.state() != DuelState::Off) {
      return sendError(409, "other_game", "Gerade läuft ein Wolken-Duell. Erst das Duell beenden.");
    }
    if (ctx->feel.state() != FeelState::Off) {
      return sendError(409, "other_game", "Gerade läuft „Bauchgefühl“. Erst dieses Spiel beenden.");
    }
  }
  const VoteErr e = ctx->vote.join(millis(), id, idLen, name, nameLen, guest, color);
  if (e != VoteErr::None) return sendVoteError(e, "color");
  char buf[app::ROU_ID_LEN + 1];
  sendVote(guest ? nullptr : voteMeId(id, idLen, buf));
}

// {"action": "next" (q, round) | "vote" (id, for, round) | "reveal" (round) | "remove" (uid) | "wake" | "end" (confirm)}
void handleVoteAction() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *action = nullptr, *id = nullptr;
  size_t actionLen = 0, idLen = 0;
  bool hasRound = false, hasQ = false, hasFor = false, hasUid = false, confirm = false;
  uint32_t round = 0;
  int32_t q = 0, forUid = 0, uid = 0;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "action")) {
      if (!readStr(v, k, &action, &actionLen)) return;
    } else if (!strcmp(k, "id")) {
      if (!readStr(v, k, &id, &idLen)) return;
    } else if (!strcmp(k, "round")) {
      if (!v.is<uint32_t>()) return sendError(400, "invalid_type", "Ganze Zahl ≥ 0 erwartet.", k);
      round = v.as<uint32_t>();
      hasRound = true;
    } else if (!strcmp(k, "q")) {
      if (!readInt(v, k, &q)) return;
      hasQ = true;
    } else if (!strcmp(k, "for")) {
      if (!readInt(v, k, &forUid)) return;
      hasFor = true;
    } else if (!strcmp(k, "uid")) {
      if (!readInt(v, k, &uid)) return;
      hasUid = true;
    } else if (!strcmp(k, "confirm")) {
      if (!readBool(v, k, &confirm)) return;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  if (!action) return sendError(400, "invalid_type", "Aktion fehlt.", "action");
  const uint32_t now = millis();
  Vote& vt = ctx->vote;
  VoteErr e = VoteErr::None;
  const bool needsRound = !strcmp(action, "next") || !strcmp(action, "vote") || !strcmp(action, "reveal");
  if (needsRound && !hasRound) return sendError(400, "invalid_type", "Rundennummer „round“ fehlt.", "round");
  if (!strcmp(action, "next")) {
    if (!hasQ || q < 0 || q > app::VOTE_Q_MAX) return sendError(400, "out_of_range", "Fragennummer „q“ 0 bis 1999.", "q");
    e = vt.next(now, round, (uint16_t)q);
  } else if (!strcmp(action, "vote")) {
    if (!hasFor || forUid < 1 || forUid > 255) return sendError(400, "out_of_range", "Wen wählst du? („for“ fehlt)", "for");
    e = vt.vote(now, id, idLen, (uint8_t)forUid, round);
  } else if (!strcmp(action, "reveal")) {
    e = vt.reveal(now, round, VoteBy::Button);
  } else if (!strcmp(action, "remove")) {
    if (!hasUid || uid < 1 || uid > 255) return sendError(400, "out_of_range", "Spieler „uid“ fehlt.", "uid");
    e = vt.remove(now, (uint8_t)uid);
  } else if (!strcmp(action, "wake")) {
    vt.wake(now);
  } else if (!strcmp(action, "end")) {
    if (!confirm) return sendError(400, "confirmation_required", "Bestätigung fehlt ({\"confirm\": true}).", "confirm");
    vt.end();
  } else {
    return sendError(400, "out_of_range", "Unbekannte Aktion.", "action");
  }
  if (e != VoteErr::None) return sendVoteError(e, "for");
  char buf[app::ROU_ID_LEN + 1];
  sendVote(voteMeId(id, idLen, buf));
}

// Teil-Update: {"pullReveal": true, "open": false, "cats": 127}
void handleVoteSettings() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  VoteSettingsPatch p;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "pullReveal")) {
      if (!readBool(v, k, &p.pullReveal)) return;
      p.hasPullReveal = true;
    } else if (!strcmp(k, "open")) {
      if (!readBool(v, k, &p.open)) return;
      p.hasOpen = true;
    } else if (!strcmp(k, "cats")) {
      if (!readInt(v, k, &p.cats)) return;
      p.hasCats = true;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  const VoteErr e = ctx->vote.applySettings(millis(), p);
  if (e == VoteErr::OutOfRange) return sendError(400, "out_of_range", "Mindestens eine Fragenart.", "cats");
  if (e != VoteErr::None) return sendVoteError(e);
  sendVote(nullptr);
}

// GET: eigene Fragen. POST {"add": "Text"} oder {"remove": 3}.
void handleVoteQuestions() {
  if (server.method() == HTTP_GET) {
    if (!requireMethod(HTTP_GET, "GET, POST")) return;
    return sendVoteQuestions();
  }
  JsonDocument doc;
  if (!readBody(doc, "GET, POST")) return;
  JsonObject obj = doc.as<JsonObject>();
  if (obj.size() != 1) return sendError(400, "validation_failed", "Genau eines von „add“ oder „remove“ angeben.");
  JsonPair kv = *obj.begin();
  const char* k = kv.key().c_str();
  JsonVariant v = kv.value();
  if (!strcmp(k, "add")) {
    const char* text = nullptr;
    size_t len = 0;
    if (!readStr(v, k, &text, &len)) return;
    const VoteErr e = ctx->vote.addQuestion(millis(), text, len);
    if (e != VoteErr::None) return sendVoteError(e);
  } else if (!strcmp(k, "remove")) {
    if (!v.is<uint16_t>()) return sendError(400, "invalid_type", "Fragen-ID erwartet.", k);
    ctx->vote.removeQuestion(millis(), v.as<uint16_t>());
  } else {
    return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
  }
  sendVoteQuestions();
}

// ---- Bauchgefühl (ab FW 0.10.0) -----------------------------------------------

void sendFeelError(FeelErr e, const char* field = nullptr) {
  switch (e) {
    case FeelErr::InvalidId: return sendError(400, "invalid_id", "Ungültige Spieler-ID.", "id");
    case FeelErr::InvalidName:
      return sendError(400, "invalid_name", "Bitte einen Namen mit 1 bis 24 Zeichen eingeben, ohne Steuerzeichen.",
                       "name");
    case FeelErr::NameTaken: return sendError(409, "name_taken", "Diesen Namen hat schon jemand in der Runde.", "name");
    case FeelErr::Full: return sendError(409, "full", "Schon 8 Spieler – mehr Farben hat der Ring nicht.");
    case FeelErr::ColorTaken: return sendError(409, "color_taken", "Die Farbe hat schon jemand.", "color");
    case FeelErr::OutOfRange: return sendError(400, "out_of_range", "Wert außerhalb des Bereichs.", field);
    case FeelErr::Busy: return sendError(409, "busy", "Gerade nicht möglich – erst die Runde zu Ende spielen.");
    case FeelErr::TooFew:
      return sendError(409, "too_few_players",
                       ctx->feel.settings().teams ? "Im Team-Modus braucht jedes Team mindestens 2 Leute."
                                                  : "Es braucht mindestens 2 Spieler mit eigenem Handy.");
    case FeelErr::NotPlayer: return sendError(409, "not_player", "Erst mitspielen.");
    case FeelErr::Psychic: return sendError(409, "psychic", "Du bist Hellseher – du gibst nur den Hinweis.");
    case FeelErr::NotPsychic: return sendError(409, "not_psychic", "Das darf nur der Hellseher.");
    case FeelErr::WrongTeam: return sendError(409, "wrong_team", "Das macht gerade das andere Team.");
    case FeelErr::WrongState: return sendError(409, "wrong_state", "Gerade nicht möglich.");
    case FeelErr::NoSide: return sendError(409, "no_side", "Das andere Team tippt noch: links oder rechts?");
    case FeelErr::Stale: return sendError(409, "stale", "Die Runde ist schon weiter.");
    case FeelErr::InvalidCard:
      return sendError(400, "invalid_card", "Karte: zwei Begriffe mit je 1 bis 30 Zeichen.", field ? field : "add");
    case FeelErr::CardsFull: return sendError(409, "cards_full", "Schon 15 eigene Karten. Erst eine löschen.");
    case FeelErr::InvalidClue: return sendError(400, "invalid_clue", "Hinweis: höchstens 40 Zeichen.", "text");
    case FeelErr::EmptyPatch: return sendError(400, "empty_patch", "Keine änderbaren Felder übergeben.");
    case FeelErr::None: break;
  }
  sendError(500, "internal_error", "Unerwarteter Zustand.");
}

const char* feelByName(FeelBy b) { return b == FeelBy::Pull ? "pull" : b == FeelBy::Auto ? "auto" : "button"; }

// Voller Zustand. me = geheime ID des fragenden Handys (aus ?id=…). Das Ziel steht nur für den
// Hellseher drin, bis aufgelöst ist.
void sendFeel(const char* me) {
  const Feel& f = ctx->feel;
  const uint32_t now = millis();
  const FeelState st = f.state();
  const bool shown = st == FeelState::Reveal || st == FeelState::Result || st == FeelState::Over;
  const bool inRound = st == FeelState::Guess || st == FeelState::Locked || shown;
  JsonDocument doc;
  doc["ok"] = true;
  doc["fv"] = f.version();
  doc["state"] = feelStateName(st);
  doc["asleep"] = f.asleep();
  doc["sleepInMs"] = f.sleepInMs(now);
  doc["stateMs"] = f.stateElapsed(now);
  doc["round"] = f.round();
  doc["turn"] = f.turn();
  doc["partie"] = f.partie();
  doc["q"] = f.question();
  doc["maxPlayers"] = app::FEEL_MAX_PLAYERS;
  doc["enough"] = f.enough();
  const int si = f.seerIndex();
  if (si >= 0 && inRound) doc["seer"] = f.player((uint8_t)si).uid; else doc["seer"] = nullptr;
  doc["seerTeam"] = f.seerTeam();
  doc["pos"] = f.pos();
  doc["mover"] = f.mover();
  doc["clue"] = f.clueText();
  if (f.sideTip() >= 0) doc["side"] = f.sideTip(); else doc["side"] = nullptr;
  doc["sideBy"] = f.sideBy();
  doc["ready"] = f.ready();
  doc["autoInMs"] = f.autoInMs(now);
  doc["autoMs"] = app::FEEL_AUTO_MS;
  doc["leadMs"] = app::FEEL_LEAD_MS;
  doc["zoneMs"] = app::FEEL_ZONE_STEP_MS;
  doc["finaleMs"] = app::FEEL_FINALE_MS;
  doc["by"] = feelByName(f.revealBy());
  doc["points"] = shown ? f.points() : 0;
  doc["sidePts"] = shown ? f.sidePoints() : 0;
  JsonArray sc = doc["score"].to<JsonArray>();
  sc.add(f.score(0));
  sc.add(f.score(1));
  doc["best"] = f.best();
  doc["newBest"] = st == FeelState::Over && f.newBest();
  doc["maxScore"] = f.maxScore();
  const int mi = me ? f.findById(me) : -1;
  if (mi >= 0) {
    JsonObject m = doc["me"].to<JsonObject>();
    m["uid"] = f.player((uint8_t)mi).uid;
    m["seer"] = mi == si && inRound;
  } else {
    doc["me"] = nullptr;
  }
  // Ziel: dem Hellseher während der Runde, allen nach der Auflösung
  if ((mi >= 0 && mi == si && inRound) || shown) doc["target"] = f.target(); else doc["target"] = nullptr;
  JsonArray ps = doc["players"].to<JsonArray>();
  for (uint8_t i = 0; i < f.playerCount(); i++) {
    const FeelPlayer& p = f.player(i);
    uint8_t first, count;
    f.segment(i, &first, &count);
    JsonObject j = ps.add<JsonObject>();
    j["uid"] = p.uid;
    j["name"] = p.name;
    j["color"] = p.color;
    j["team"] = p.team;
    j["first"] = first;
    j["count"] = count;
    j["seer"] = p.seer;
    j["bulls"] = p.bulls;
    j["turns"] = p.turns;
  }
  // Rückblick der Partie: [Karte, Ziel, Zeiger, Punkte, uid Hellseher, Team, Tipp (−1/0/1), Tipp-Punkt, Hinweis]
  JsonArray hs = doc["history"].to<JsonArray>();
  for (uint8_t i = 0; i < f.turnCount(); i++) {
    const FeelTurn& t = f.turnAt(i);
    JsonArray a = hs.add<JsonArray>();
    a.add(t.q);
    a.add(t.target);
    a.add(t.pos);
    a.add(t.points);
    a.add(t.seer);
    a.add(t.team);
    a.add(t.side);
    a.add(t.sidePts);
    a.add(t.clue);
  }
  JsonObject se = doc["settings"].to<JsonObject>();
  se["pullReveal"] = f.settings().pullReveal;
  se["mirror"] = f.settings().mirror;
  se["teams"] = f.settings().teams;
  se["rounds"] = f.settings().rounds;
  se["cats"] = f.settings().cats;
  doc["cv"] = f.cardsVersion();
  doc["cardCount"] = f.cardCount();
  sendJson(200, doc);
}

void sendFeelCards() {
  const Feel& f = ctx->feel;
  JsonDocument doc;
  doc["ok"] = true;
  doc["cv"] = f.cardsVersion();
  doc["max"] = app::FEEL_MAX_CARDS;
  doc["base"] = app::FEEL_OWN_BASE;
  JsonArray arr = doc["cards"].to<JsonArray>();
  for (uint8_t i = 0; i < f.cardCount(); i++) {
    JsonObject c = arr.add<JsonObject>();
    c["id"] = f.ownCard(i).id;
    c["text"] = f.ownCard(i).text;
  }
  sendJson(200, doc);
}

void handleFeel() {
  if (!requireMethod(HTTP_GET, "GET")) return;
  const String id = server.arg("id");
  char buf[app::ROU_ID_LEN + 1];
  sendFeel(voteMeId(id.c_str(), id.length(), buf));
}

// {"id": "k3j9x0ab", "name": "Mia", "color": 5, "team": 0}
void handleFeelJoin() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *id = nullptr, *name = nullptr;
  size_t idLen = 0, nameLen = 0;
  int32_t color = -1, team = -1;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "id")) {
      if (!readStr(v, k, &id, &idLen)) return;
    } else if (!strcmp(k, "name")) {
      if (!readStr(v, k, &name, &nameLen)) return;
    } else if (!strcmp(k, "color")) {
      if (!readInt(v, k, &color)) return;
    } else if (!strcmp(k, "team")) {
      if (!readInt(v, k, &team)) return;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  if (!id) return sendError(400, "invalid_id", "Spieler-ID fehlt.", "id");
  if (!name) return sendError(400, "invalid_name", "Name fehlt.", "name");
  if (ctx->feel.state() == FeelState::Off) {
    if (ctx->rou.state() != RouState::Off) {
      return sendError(409, "other_game", "Gerade läuft das Shisha-Roulette. Erst das Roulette beenden.");
    }
    if (ctx->duel.state() != DuelState::Off) {
      return sendError(409, "other_game", "Gerade läuft ein Wolken-Duell. Erst das Duell beenden.");
    }
    if (ctx->vote.state() != VoteState::Off) {
      return sendError(409, "other_game", "Gerade läuft „Wer würde eher?“. Erst dieses Spiel beenden.");
    }
  }
  const FeelErr e = ctx->feel.join(millis(), id, idLen, name, nameLen, color, team);
  if (e != FeelErr::None) return sendFeelError(e, team < -1 || team > 1 ? "team" : "color");
  char buf[app::ROU_ID_LEN + 1];
  sendFeel(voteMeId(id, idLen, buf));
}

// {"action": "next" (q, round) | "card" (id, q, round) | "clue" (id, text, round) | "move" (id, pos, round)
//  | "lock" / "unlock" (id, round) | "side" (id, side, round) | "reveal" (round) | "remove" (uid) | "wake"
//  | "end" (confirm)}
void handleFeelAction() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  const char *action = nullptr, *id = nullptr, *text = nullptr;
  size_t actionLen = 0, idLen = 0, textLen = 0;
  bool hasRound = false, hasQ = false, hasPos = false, hasSide = false, hasUid = false, confirm = false;
  uint32_t round = 0;
  int32_t q = 0, pos = 0, sd = 0, uid = 0;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "action")) {
      if (!readStr(v, k, &action, &actionLen)) return;
    } else if (!strcmp(k, "id")) {
      if (!readStr(v, k, &id, &idLen)) return;
    } else if (!strcmp(k, "text")) {
      if (!readStr(v, k, &text, &textLen)) return;
    } else if (!strcmp(k, "round")) {
      if (!v.is<uint32_t>()) return sendError(400, "invalid_type", "Ganze Zahl ≥ 0 erwartet.", k);
      round = v.as<uint32_t>();
      hasRound = true;
    } else if (!strcmp(k, "q")) {
      if (!readInt(v, k, &q)) return;
      hasQ = true;
    } else if (!strcmp(k, "pos")) {
      if (!readInt(v, k, &pos)) return;
      hasPos = true;
    } else if (!strcmp(k, "side")) {
      if (!readInt(v, k, &sd)) return;
      hasSide = true;
    } else if (!strcmp(k, "uid")) {
      if (!readInt(v, k, &uid)) return;
      hasUid = true;
    } else if (!strcmp(k, "confirm")) {
      if (!readBool(v, k, &confirm)) return;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  if (!action) return sendError(400, "invalid_type", "Aktion fehlt.", "action");
  const uint32_t now = millis();
  Feel& f = ctx->feel;
  FeelErr e = FeelErr::None;
  const char* field = nullptr;
  const bool needsRound = strcmp(action, "remove") && strcmp(action, "wake") && strcmp(action, "end");
  if (needsRound && !hasRound) return sendError(400, "invalid_type", "Rundennummer „round“ fehlt.", "round");
  const bool qOk = hasQ && q >= 0 && q <= app::FEEL_Q_MAX;
  if (!strcmp(action, "next")) {
    if (!qOk) return sendError(400, "out_of_range", "Kartennummer „q“ 0 bis 1999.", "q");
    e = f.next(now, round, (uint16_t)q);
  } else if (!strcmp(action, "card")) {
    if (!qOk) return sendError(400, "out_of_range", "Kartennummer „q“ 0 bis 1999.", "q");
    e = f.card(now, id, idLen, round, (uint16_t)q);
  } else if (!strcmp(action, "clue")) {
    e = f.clue(now, id, idLen, round, text ? text : "", textLen);
  } else if (!strcmp(action, "move")) {
    if (!hasPos) return sendError(400, "out_of_range", "Zeigerposition „pos“ 0 bis 100.", "pos");
    field = "pos";
    e = f.move(now, id, idLen, round, pos);
  } else if (!strcmp(action, "lock")) {
    e = f.lock(now, id, idLen, round);
  } else if (!strcmp(action, "unlock")) {
    e = f.unlock(now, id, idLen, round);
  } else if (!strcmp(action, "side")) {
    if (!hasSide) return sendError(400, "out_of_range", "Links (0) oder rechts (1)? („side“ fehlt)", "side");
    field = "side";
    e = f.side(now, id, idLen, round, sd);
  } else if (!strcmp(action, "reveal")) {
    e = f.reveal(now, round, FeelBy::Button);
  } else if (!strcmp(action, "remove")) {
    if (!hasUid || uid < 1 || uid > 255) return sendError(400, "out_of_range", "Spieler „uid“ fehlt.", "uid");
    e = f.remove(now, (uint8_t)uid);
  } else if (!strcmp(action, "wake")) {
    f.wake(now);
  } else if (!strcmp(action, "end")) {
    if (!confirm) return sendError(400, "confirmation_required", "Bestätigung fehlt ({\"confirm\": true}).", "confirm");
    f.end();
  } else {
    return sendError(400, "out_of_range", "Unbekannte Aktion.", "action");
  }
  if (e != FeelErr::None) return sendFeelError(e, field);
  char buf[app::ROU_ID_LEN + 1];
  sendFeel(voteMeId(id, idLen, buf));
}

// Teil-Update: {"pullReveal": true, "mirror": false, "teams": false, "rounds": 7, "cats": 127}
void handleFeelSettings() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  FeelSettingsPatch p;
  for (JsonPair kv : doc.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    JsonVariant v = kv.value();
    if (!strcmp(k, "pullReveal")) {
      if (!readBool(v, k, &p.pullReveal)) return;
      p.hasPullReveal = true;
    } else if (!strcmp(k, "mirror")) {
      if (!readBool(v, k, &p.mirror)) return;
      p.hasMirror = true;
    } else if (!strcmp(k, "teams")) {
      if (!readBool(v, k, &p.teams)) return;
      p.hasTeams = true;
    } else if (!strcmp(k, "rounds")) {
      if (!readInt(v, k, &p.rounds)) return;
      p.hasRounds = true;
    } else if (!strcmp(k, "cats")) {
      if (!readInt(v, k, &p.cats)) return;
      p.hasCats = true;
    } else {
      return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
    }
  }
  const FeelErr e = ctx->feel.applySettings(millis(), p);
  if (e == FeelErr::OutOfRange) {
    return p.hasRounds && (p.rounds < app::FEEL_MIN_ROUNDS || p.rounds > app::FEEL_MAX_ROUNDS)
               ? sendError(400, "out_of_range", "Runden je Partie: 3 bis 15.", "rounds")
               : sendError(400, "out_of_range", "Mindestens eine Kartenart.", "cats");
  }
  if (e == FeelErr::Busy) return sendError(409, "busy", "Teams erst nach der Partie umstellen.", "teams");
  if (e != FeelErr::None) return sendFeelError(e);
  sendFeel(nullptr);
}

// GET: eigene Karten. POST {"add": "links|rechts"} oder {"remove": 3}.
void handleFeelCards() {
  if (server.method() == HTTP_GET) {
    if (!requireMethod(HTTP_GET, "GET, POST")) return;
    return sendFeelCards();
  }
  JsonDocument doc;
  if (!readBody(doc, "GET, POST")) return;
  JsonObject obj = doc.as<JsonObject>();
  if (obj.size() != 1) return sendError(400, "validation_failed", "Genau eines von „add“ oder „remove“ angeben.");
  JsonPair kv = *obj.begin();
  const char* k = kv.key().c_str();
  JsonVariant v = kv.value();
  if (!strcmp(k, "add")) {
    const char* text = nullptr;
    size_t len = 0;
    if (!readStr(v, k, &text, &len)) return;
    const FeelErr e = ctx->feel.addCard(millis(), text, len);
    if (e != FeelErr::None) return sendFeelError(e);
  } else if (!strcmp(k, "remove")) {
    if (!v.is<uint16_t>()) return sendError(400, "invalid_type", "Karten-ID erwartet.", k);
    ctx->feel.removeCard(millis(), v.as<uint16_t>());
  } else {
    return sendError(400, "unknown_field", "Unbekanntes Feld.", k);
  }
  sendFeelCards();
}


}  // namespace

void webBegin(WebContext* c) {
  ctx = c;
  WiFi.mode(WIFI_AP);
  // offen, solange AP_PASSWORD leer ist (01 SAF-01); Kanal 1, sichtbar, bis zu AP_MAX_CLIENTS Geräte
  WiFi.softAP(app::AP_SSID, app::AP_PASSWORD, 1, 0, app::AP_MAX_CLIENTS);
  apHost = WiFi.softAPIP().toString();
  WiFi.setTxPower(static_cast<wifi_power_t>(app::WIFI_TX_POWER_QDBM));  // erst nach softAP wirksam

  static const char* headers[] = {"Content-Type", "If-None-Match"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_ANY, handleRoot);
  server.on("/api/status", HTTP_ANY, handleStatus);
  server.on("/api/live", HTTP_ANY, handleLive);
  server.on("/api/leaderboard", HTTP_ANY, handleLeaderboard);
  server.on("/api/config", HTTP_ANY, handleConfig);
  server.on("/api/name", HTTP_ANY, handleName);
  server.on("/api/leaderboard/reset", HTTP_ANY, handleLeaderboardReset);
  server.on("/api/sensor/calibrate", HTTP_ANY, handleCalibrate);
  server.on("/api/roulette", HTTP_ANY, handleRoulette);
  server.on("/api/roulette/join", HTTP_ANY, handleRouletteJoin);
  server.on("/api/roulette/leave", HTTP_ANY, handleRouletteLeave);
  server.on("/api/roulette/action", HTTP_ANY, handleRouletteAction);
  server.on("/api/roulette/settings", HTTP_ANY, handleRouletteSettings);
  server.on("/api/roulette/cards", HTTP_ANY, handleRouletteCards);
  server.on("/api/duel", HTTP_ANY, handleDuel);
  server.on("/api/duel/action", HTTP_ANY, handleDuelAction);
  server.on("/api/vote", HTTP_ANY, handleVote);
  server.on("/api/vote/join", HTTP_ANY, handleVoteJoin);
  server.on("/api/vote/action", HTTP_ANY, handleVoteAction);
  server.on("/api/vote/settings", HTTP_ANY, handleVoteSettings);
  server.on("/api/vote/questions", HTTP_ANY, handleVoteQuestions);
  server.on("/api/feel", HTTP_ANY, handleFeel);
  server.on("/api/feel/join", HTTP_ANY, handleFeelJoin);
  server.on("/api/feel/action", HTTP_ANY, handleFeelAction);
  server.on("/api/feel/settings", HTTP_ANY, handleFeelSettings);
  server.on("/api/feel/cards", HTTP_ANY, handleFeelCards);
  server.onNotFound([] { sendError(404, "not_found", "Pfad unbekannt."); });
  server.begin();
}

void webLoop() { server.handleClient(); }
