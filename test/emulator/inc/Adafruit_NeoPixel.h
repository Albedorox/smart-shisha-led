#pragma once
#include <Arduino.h>
#define NEO_GRB 0
#define NEO_KHZ800 0
class Adafruit_NeoPixel {
 public:
  Adafruit_NeoPixel(uint16_t n, int, int) : n_(n) {}
  void begin() {}
  void clear() { memset(px_, 0, sizeof(px_)); }
  void show();
  void setPixelColor(uint16_t i, uint8_t r, uint8_t g, uint8_t b) { if (i < n_ && i < 64) { px_[i][0] = r; px_[i][1] = g; px_[i][2] = b; } }
 private:
  uint16_t n_;
  uint8_t px_[64][3] = {};
};
