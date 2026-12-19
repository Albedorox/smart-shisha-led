// Host-Emulator: läuft die echte ShishaLed-Firmware (ohne LIS2DW12, mit simuliertem SW-420) am PC.
// HTTP über cpp-httplib; jede Anfrage wird wie auf dem ESP32 in loop() → handleClient() bearbeitet.
// Zusatz-Endpunkte (nicht Teil der Firmware): POST /emu/pull?ms=3000 simuliert einen Zug,
// GET /emu/ring liefert die aktuellen LED-Farben.
#include <Adafruit_NeoPixel.h>
#include <WebServer.h>
#include <WiFi.h>
#include <httplib.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <deque>
#include <future>
#include <mutex>
#include <random>
#include <thread>

#include "accel_sensor.h"

void setup();
void loop();

static const auto T0 = std::chrono::steady_clock::now();
uint32_t millis() { return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - T0).count(); }
uint32_t micros() { return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - T0).count(); }
long random(long n) { static std::mt19937 g(std::random_device{}()); return n > 0 ? (long)(g() % (uint32_t)n) : 0; }
SerialC Serial;
void SerialC::printf(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
WiFiC WiFi;
static std::string g_host = "127.0.0.1";
String IPAddress::toString() const { return String(g_host); }
int WiFiC::softAPgetStationNum() { return 2; }

// ---- SW-420 simulieren: während eines Zuges Impulse alle 40 ms ----
static std::atomic<uint32_t> g_pullUntil{0};
static void (*g_isr)() = nullptr;
void attachInterrupt(int, void (*f)(), int) { g_isr = f; }
int digitalRead(uint8_t) {
  const uint32_t now = millis();
  return (int32_t)(g_pullUntil.load() - now) > 0 && (now / 40) % 2 == 0 ? HIGH : LOW;
}

// ---- LIS2DW12 fehlt: Firmware nutzt den SW-420-Pfad ----
namespace accel {
AccelProbe begin(uint16_t, bool) { return AccelProbe::NotFound; }
bool present() { return false; }
uint8_t address() { return 0; }
uint8_t chipId() { return 0; }
AccelSnapshot snapshot() { return AccelSnapshot(); }
void setThresholdPct(uint16_t) {}
void setAllAxes(bool) {}
void recalibrate() {}
}  // namespace accel

// ---- LED-Ring ----
static std::mutex g_ringMx;
static uint8_t g_ring[64][3];
static uint32_t g_shows = 0;
void Adafruit_NeoPixel::show() { std::lock_guard<std::mutex> l(g_ringMx); memcpy(g_ring, px_, sizeof(g_ring)); g_shows++; }

// ---- Webserver: Anfragen aus dem HTTP-Thread, bearbeitet in loop() ----
struct Job { EmuRequest req; std::promise<EmuResponse> done; };
static std::mutex g_qMx;
static std::deque<Job*> g_q;

String WebServer::hostHeader() { auto it = req_->headers.find("host"); return it == req_->headers.end() ? String("") : String(it->second); }
String WebServer::header(const char* n) {
  std::string k(n); for (auto& c : k) c = (char)tolower(c);
  auto it = req_->headers.find(k); return it == req_->headers.end() ? String("") : String(it->second);
}
String WebServer::arg(const char* n) {
  if (!strcmp(n, "plain")) return String(req_->body);
  auto it = req_->params.find(n); return it == req_->params.end() ? String("") : String(it->second);
}
HTTPMethod WebServer::method() { return req_->method; }
void WebServer::sendHeader(const char* n, const String& v) { res_->headers.push_back({n, v.str()}); }
void WebServer::send(int code, const char* type, const String& body) { res_->code = code; res_->type = type; res_->body = body.str(); }
void WebServer::send(int code) { res_->code = code; }
void WebServer::send_P(int code, const char* type, const char* data, size_t len) { res_->code = code; res_->type = type; res_->body.assign(data, len); }

static WebServer* g_server = nullptr;
static int g_port = 8080;
void WebServer::begin() {
  g_server = this;
  std::thread([] {
    static httplib::Server svr;
    auto forward = [](HTTPMethod m) {
      return [m](const httplib::Request& rq, httplib::Response& rs) {
        Job j;
        j.req.method = m; j.req.path = rq.path; j.req.body = rq.body;
        for (auto& p : rq.params) j.req.params[p.first] = p.second;
        for (auto& h : rq.headers) { std::string k = h.first; for (auto& c : k) c = (char)tolower(c); j.req.headers[k] = h.second; }
        auto fut = j.done.get_future();
        { std::lock_guard<std::mutex> l(g_qMx); g_q.push_back(&j); }
        EmuResponse r = fut.get();
        rs.status = r.code;
        std::string type = r.type;
        for (auto& h : r.headers) { if (h.first == "Content-Type") type = h.second; else rs.set_header(h.first, h.second); }
        rs.set_content(r.body, type.empty() ? "text/plain" : type);
      };
    };
    svr.Post("/emu/pull", [](const httplib::Request& rq, httplib::Response& rs) {
      const uint32_t ms = rq.has_param("ms") ? (uint32_t)atoi(rq.get_param_value("ms").c_str()) : 2500;
      g_pullUntil = millis() + ms;
      rs.set_content("{\"ok\":true}", "application/json");
    });
    svr.Get("/emu/ring", [](const httplib::Request&, httplib::Response& rs) {
      std::lock_guard<std::mutex> l(g_ringMx);
      std::string s = "{\"shows\":" + std::to_string(g_shows) + ",\"px\":[";
      for (int i = 0; i < 24; i++) { char b[32]; snprintf(b, sizeof b, "%s[%d,%d,%d]", i ? "," : "", g_ring[i][0], g_ring[i][1], g_ring[i][2]); s += b; }
      rs.set_content(s + "]}", "application/json");
    });
    svr.Get(".*", forward(HTTP_GET));
    svr.Post(".*", forward(HTTP_POST));
    svr.Put(".*", forward(HTTP_PUT));
    svr.Delete(".*", forward(HTTP_DELETE));
    printf("Emulator: http://%s:%d\n", g_host.c_str(), g_port);
    fflush(stdout);
    svr.listen("127.0.0.1", g_port);
  }).detach();
}
void WebServer::handleClient() {
  for (;;) {
    Job* j;
    { std::lock_guard<std::mutex> l(g_qMx); if (g_q.empty()) return; j = g_q.front(); g_q.pop_front(); }
    EmuRequest rq = j->req;
    EmuResponse rs;
    req_ = &rq; res_ = &rs;
    auto it = routes_.find(rq.path);
    if (it != routes_.end()) it->second(); else if (notFound_) notFound_();
    req_ = nullptr; res_ = nullptr;
    j->done.set_value(rs);
  }
}

int main(int argc, char** argv) {
  if (argc > 1) g_port = atoi(argv[1]);
  g_host = g_port == 80 ? "127.0.0.1" : "127.0.0.1:" + std::to_string(g_port);
  setup();
  for (;;) {
    // SW-420: steigende Flanke → ISR wie am echten Pin
    static int lastLevel = LOW;
    const int lv = digitalRead(0);
    if (lv == HIGH && lastLevel == LOW && g_isr) g_isr();
    lastLevel = lv;
    loop();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}
