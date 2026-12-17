#!/bin/sh
# Baut den Host-Emulator: die echte Firmware aus ShishaLed/ als PC-Programm mit HTTP-Server.
# Ohne LIS2DW12 (Firmware nutzt den SW-420-Pfad, Züge per POST /emu/pull?ms=3000).
# Lädt beim ersten Lauf ArduinoJson (gleiche Version wie in der CI) und cpp-httplib nach .deps/.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SRC="$HERE/../../ShishaLed"
DEPS="$HERE/.deps"
OUT="$HERE/build"
mkdir -p "$DEPS" "$OUT"
[ -f "$DEPS/ArduinoJson.h" ] || curl -fsSL -o "$DEPS/ArduinoJson.h" \
  https://github.com/bblanchon/ArduinoJson/releases/download/v7.4.2/ArduinoJson-v7.4.2.h
[ -f "$DEPS/httplib.h" ] || curl -fsSL -o "$DEPS/httplib.h" \
  https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.18.3/httplib.h

FLAGS="-std=gnu++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -DARDUINO=10800 \
  -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 \
  -DARDUINOJSON_ENABLE_PROGMEM=0 -DARDUINOJSON_ENABLE_ARDUINO_STRING=1 \
  -I$HERE/inc -I$DEPS -I$SRC"
FILES=""
for f in "$SRC"/*.cpp; do
  case "$f" in */accel_sensor.cpp) ;; *) FILES="$FILES $f" ;; esac  # I²C-Treiber ersetzt emu.cpp
done
g++ $FLAGS -include Arduino.h -x c++ "$SRC/ShishaLed.ino" -x c++ $FILES "$HERE/emu.cpp" \
  -o "$OUT/shishaled_emu" -lpthread
echo "gebaut: $OUT/shishaled_emu  (Start: $OUT/shishaled_emu 8080, dann http://127.0.0.1:8080)"
