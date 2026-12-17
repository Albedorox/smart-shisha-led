// Host-Emulator: minimales Arduino für ShishaLed (nur zum Testen am PC)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <string>
class String {
  std::string s;
 public:
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& o) : s(o) {}
  String(float v, unsigned char dec) { char b[32]; snprintf(b, sizeof b, "%.*f", dec, (double)v); s = b; }
  const char* c_str() const { return s.c_str(); }
  unsigned int length() const { return (unsigned)s.size(); }
  bool endsWith(const char* o) const { size_t n = strlen(o); return s.size() >= n && s.compare(s.size() - n, n, o) == 0; }
  bool startsWith(const char* o) const { return s.rfind(o, 0) == 0; }
  void remove(unsigned idx) { s.erase(idx); }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* o) const { return s == o; }
  bool operator!=(const char* o) const { return s != o; }
  bool concat(const char* c) { s.append(c); return true; }
  bool reserve(unsigned n) { s.reserve(n); return true; }
  char operator[](unsigned i) const { return s[i]; }
  const std::string& str() const { return s; }
};
uint32_t millis();
uint32_t micros();
long random(long);
struct SerialC { void printf(const char*, ...) __attribute__((format(printf, 2, 3))); void begin(int) {} };
extern SerialC Serial;
#define IRAM_ATTR
#define HIGH 1
#define LOW 0
#define INPUT_PULLUP 5
#define FALLING 2
#define RISING 1
inline void noInterrupts() {}
inline void interrupts() {}
int digitalRead(uint8_t);
inline void pinMode(uint8_t, uint8_t) {}
void attachInterrupt(int, void (*)(), int);
inline int digitalPinToInterrupt(int p) { return p; }
inline bool setCpuFrequencyMhz(uint32_t) { return true; }
#define PROGMEM
