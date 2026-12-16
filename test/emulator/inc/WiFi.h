#pragma once
#include <Arduino.h>
struct IPAddress { String toString() const; };
enum wifi_power_t { WIFI_POWER_8_5dBm = 34 };
#define WIFI_AP 2
struct WiFiC {
  void mode(int) {}
  bool softAP(const char*, const char*, int, int, int) { return true; }
  IPAddress softAPIP() { return IPAddress(); }
  bool setTxPower(wifi_power_t) { return true; }
  int softAPgetStationNum();
};
extern WiFiC WiFi;
