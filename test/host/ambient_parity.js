// Vergleicht die Effekt-Vorschau der Web-App (web/index.html, „Amb“) Bild für Bild mit der Firmware (ambient_fx.cpp).
// Aufruf: make parity
const fs = require("fs"), path = require("path");
const html = fs.readFileSync(path.join(__dirname, "../../web/index.html"), "utf8");
const m = html.match(/\/\*AMB-ANFANG\*\/([\s\S]*?)\/\*AMB-ENDE\*\//);
if (!m) { console.error("Amb in web/index.html nicht gefunden"); process.exit(1); }
const Amb = new Function(m[1] + "; return Amb;")();
let n = 0;
const bad = {}, seen = new Set();
for (const line of fs.readFileSync(0, "utf8").trim().split("\n")) {
  const [name, t, a, hex] = line.split(" ");
  n++;
  if (name === "speed") { if (Amb.speedFactor(+t) !== +a) bad.speed = line; continue; }
  seen.add(name);
  const got = Amb.draw(name, +t, a.split(",").map(Number)).flat().map(v => v.toString(16).padStart(2, "0")).join("");
  if (got !== hex && !bad[name]) bad[name] = `t=${t}\n  Firmware ${hex}\n  Web-App  ${got}`;
}
// Auswahl in der Web-App und Effekte der Firmware müssen übereinstimmen
const list = [...html.match(/const EFFECTS = (\[.*\]);/)[1].matchAll(/\["(\w+)", "/g)].map(x => x[1]);
if (list.slice().sort().join() !== [...seen].sort().join()) bad.liste = list.join();
for (const k in bad) console.error("FEHLER", k, bad[k]);
console.log(`${n} Zeilen verglichen, ${Object.keys(bad).length} Abweichungen`);
process.exit(Object.keys(bad).length ? 1 : 0);
