#include "accel_sensor.h"

#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "app_config.h"
#include "time_util.h"

namespace {

// Register LIS2DW12 (Datenblatt DS11906, Application Note AN5038)
constexpr uint8_t REG_WHO_AM_I     = 0x0F;
constexpr uint8_t REG_CTRL1        = 0x20;  // ODR[7:4] MODE[3:2] LP_MODE[1:0]
constexpr uint8_t REG_CTRL2        = 0x21;  // BOOT SOFT_RESET - CS_PU_DISC BDU IF_ADD_INC I2C_DISABLE SIM
constexpr uint8_t REG_CTRL6        = 0x25;  // BW_FILT[7:6] FS[5:4] FDS LOW_NOISE - -
constexpr uint8_t REG_OUT_X_L      = 0x28;
constexpr uint8_t REG_FIFO_CTRL    = 0x2E;  // FMode[7:5] FTH[4:0]
constexpr uint8_t REG_FIFO_SAMPLES = 0x2F;  // FIFO_FTH FIFO_OVR DIFF[5:0]

constexpr uint8_t ID_LIS2DW12       = 0x44;
constexpr uint8_t CTRL1_400HZ_HP    = 0x74;  // 400 Hz, High-Performance
constexpr uint8_t CTRL2_BDU_INC     = 0x0C;  // BDU + Adress-Autoinkrement
constexpr uint8_t CTRL6_2G_LOWNOISE = 0x04;  // Filter ODR/2, ±2 g, LOW_NOISE
constexpr uint8_t FIFO_BYPASS       = 0x00;
constexpr uint8_t FIFO_CONTINUOUS   = 0xC0;  // FMode 110

uint8_t addr  = 0;
uint8_t chip  = 0;
bool    found = false;

AccelDetector     detector;   // gehört dem Lesetask
SemaphoreHandle_t lock = nullptr;

// geschützt durch lock
AccelSnapshot shared;
uint16_t      wantPct   = app::DEFAULT_THRESHOLD_PCT;
bool          wantAll   = app::DEFAULT_ALL_AXES;
bool          wantCalib = false;

// nur im Lesetask
bool     lost = false;
uint32_t lastOkMs = 0, lastSampleMs = 0, lastTryMs = 0;
uint32_t i2cErrors = 0, fifoOverruns = 0;

bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool readRegs(uint8_t reg, uint8_t* buf, uint8_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

bool readReg(uint8_t reg, uint8_t& val) { return readRegs(reg, &val, 1); }

bool probe(uint8_t a) {
  Wire.beginTransmission(a);
  return Wire.endTransmission() == 0;
}

// Zurücksetzen und einstellen wie im Testsketch B0_Beschleunigung. Ob Reset und Boot
// quittiert werden, ist egal; entscheidend ist, dass die Einstellung danach zurückgelesen wird.
bool configure() {
  writeReg(REG_CTRL2, 0x40);  // SOFT_RESET
  delay(5);
  writeReg(REG_CTRL2, 0x80);  // BOOT: Abgleichwerte neu laden
  delay(25);
  bool ok = writeReg(REG_CTRL2, CTRL2_BDU_INC);
  ok &= writeReg(REG_CTRL6, CTRL6_2G_LOWNOISE);
  ok &= writeReg(REG_FIFO_CTRL, FIFO_BYPASS);  // leert den FIFO
  ok &= writeReg(REG_FIFO_CTRL, FIFO_CONTINUOUS);
  ok &= writeReg(REG_CTRL1, CTRL1_400HZ_HP);
  uint8_t c1 = 0, c6 = 0;
  ok &= readReg(REG_CTRL1, c1) && readReg(REG_CTRL6, c6);
  return ok && c1 == CTRL1_400HZ_HP && c6 == CTRL6_2G_LOWNOISE;
}

void publish() {
  xSemaphoreTake(lock, portMAX_DELAY);
  shared.st = detector.status();
  if (lost) {
    shared.st.active = false;
    shared.st.above = false;
  }
  shared.lost = lost;
  shared.atMs = millis();
  shared.i2cErrors = i2cErrors;
  shared.fifoOverruns = fifoOverruns;
  xSemaphoreGive(lock);
}

void pollOnce() {
  xSemaphoreTake(lock, portMAX_DELAY);
  const uint16_t pct = wantPct;
  const bool all = wantAll;
  const bool calib = wantCalib;
  wantCalib = false;
  xSemaphoreGive(lock);
  if (pct != detector.thresholdPct()) detector.setThresholdPct(pct);
  if (all != detector.allAxes()) detector.setAllAxes(all);
  if (calib) detector.recalibrate();

  const uint32_t now = millis();
  if (lost) {
    if (elapsed(now, lastTryMs) < app::ACCEL_RETRY_MS) return;
    lastTryMs = now;
    uint8_t id = 0;
    if (readReg(REG_WHO_AM_I, id) && id == ID_LIS2DW12 && configure()) {
      lost = false;
      lastOkMs = lastSampleMs = millis();
      detector.begin(pct, all);  // Filter und Ruhe neu
      Serial.println("LIS2DW12 wieder verbunden");
    }
    publish();
    return;
  }

  uint8_t fs = 0;
  if (!readReg(REG_FIFO_SAMPLES, fs)) {
    i2cErrors++;
  } else {
    lastOkMs = now;
    if (fs & 0x40) fifoOverruns++;
    const uint8_t count = fs & 0x3F;  // DIFF5..0, 32 = voll
    for (uint8_t i = 0; i < count; i++) {
      uint8_t b[6];
      if (!readRegs(REG_OUT_X_L, b, 6)) {
        i2cErrors++;
        break;
      }
      const int16_t rx = (int16_t)((uint16_t)b[1] << 8 | b[0]) >> 2;
      const int16_t ry = (int16_t)((uint16_t)b[3] << 8 | b[2]) >> 2;
      const int16_t rz = (int16_t)((uint16_t)b[5] << 8 | b[4]) >> 2;
      detector.addSample(rx * app::ACCEL_MG_PER_LSB, ry * app::ACCEL_MG_PER_LSB, rz * app::ACCEL_MG_PER_LSB);
      lastSampleMs = now;
    }
  }
  if (elapsed(now, lastOkMs) >= app::ACCEL_LOST_MS || elapsed(now, lastSampleMs) >= app::ACCEL_LOST_MS) {
    lost = true;
    lastTryMs = now;
    Serial.println("LIS2DW12 antwortet nicht mehr, versuche neu zu verbinden");
  }
  publish();
}

void readerTask(void*) {
  for (;;) {
    pollOnce();
    vTaskDelay(pdMS_TO_TICKS(app::ACCEL_POLL_MS));
  }
}

}  // namespace

namespace accel {

AccelProbe begin(uint16_t thresholdPct, bool allAxes) {
  Wire.begin((int)app::PIN_SDA, (int)app::PIN_SCL, app::I2C_HZ);
  const uint8_t candidates[] = {0x19, 0x18};
  AccelProbe result = AccelProbe::NotFound;
  for (uint8_t a : candidates) {
    if (!probe(a)) continue;
    addr = a;
    uint8_t id = 0;
    if (!readReg(REG_WHO_AM_I, id)) continue;
    chip = id;
    if (id == ID_LIS2DW12) {
      result = AccelProbe::Found;
      break;
    }
    result = AccelProbe::WrongChip;
  }
  if (result != AccelProbe::Found) {
    if (result == AccelProbe::NotFound) addr = 0;
    return result;
  }

  found = true;
  lock = xSemaphoreCreateMutex();
  wantPct = thresholdPct;
  wantAll = allAxes;
  bool ok = false;
  for (uint8_t i = 0; i < 3 && !ok; i++) ok = configure();
  lost = !ok;  // der Task versucht es dann weiter
  lastOkMs = lastSampleMs = lastTryMs = millis();
  detector.begin(thresholdPct, allAxes);
  publish();
  xTaskCreate(readerTask, "accel", 4096, nullptr, 3, nullptr);
  return result;
}

bool present() { return found; }
uint8_t address() { return addr; }
uint8_t chipId() { return chip; }

AccelSnapshot snapshot() {
  AccelSnapshot s;
  if (!found) return s;
  xSemaphoreTake(lock, portMAX_DELAY);
  s = shared;
  xSemaphoreGive(lock);
  return s;
}

void setThresholdPct(uint16_t pct) {
  if (!found) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  wantPct = pct;
  xSemaphoreGive(lock);
}

void setAllAxes(bool all) {
  if (!found) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  wantAll = all;
  xSemaphoreGive(lock);
}

void recalibrate() {
  if (!found) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  wantCalib = true;
  xSemaphoreGive(lock);
}

}  // namespace accel
