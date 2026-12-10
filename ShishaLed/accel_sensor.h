// Beschleunigungssensor LIS2DW12 an I²C (nur ESP32).
//
// begin() sucht den Sensor beim Start an 0x19 (SDO offen) und 0x18 (SDO an GND) und prüft die
// Chip-Kennung. Ein eigener FreeRTOS-Task liest alle 20 ms den FIFO (400 Hz, 32 Plätze) und
// füttert den AccelDetector. So gehen auch dann keine Messwerte verloren, wenn der Webserver
// die Hauptschleife kurz aufhält. Die Hauptschleife holt sich alle 10 ms eine Kopie des Zustands.
// Fällt der Sensor aus (Kabel lose), meldet er „lost“ und wird jede Sekunde neu verbunden.
#pragma once

#include <stdint.h>

#include "accel_detector.h"

enum class AccelProbe : uint8_t {
  Found,      // LIS2DW12 gefunden, Task läuft
  NotFound,   // nichts an 0x18/0x19 → SW-420 verwenden
  WrongChip,  // anderer Chip an 0x18/0x19 (z. B. LIS2DS12) → SW-420 verwenden
};

struct AccelSnapshot {
  AccelStatus st;
  bool        lost         = false;  // Sensor antwortet nicht oder liefert keine Werte
  uint32_t    atMs         = 0;      // millis() der letzten Aktualisierung
  uint32_t    i2cErrors    = 0;
  uint32_t    fifoOverruns = 0;
};

namespace accel {

AccelProbe    begin(uint16_t thresholdPct, bool allAxes);
bool          present();   // begin() hat einen LIS2DW12 gefunden
uint8_t       address();   // I²C-Adresse des gefundenen Chips, 0 ohne
uint8_t       chipId();    // WHO_AM_I des gefundenen Chips, 0 ohne
AccelSnapshot snapshot();

// Werden vom Lesetask beim nächsten Durchlauf übernommen.
void setThresholdPct(uint16_t pct);
void setAllAxes(bool all);
void recalibrate();

}  // namespace accel
