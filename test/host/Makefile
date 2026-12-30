# Host-Tests der Firmware-Kernlogik: `make` baut und startet die Tests.
CXX      ?= g++
SRC_DIR  := ../../ShishaLed
CXXFLAGS := -std=c++17 -O1 -g -Wall -Wextra -Werror -I$(SRC_DIR) -fsanitize=address,undefined -fno-sanitize-recover=all

CORE  := color_math utf8_util config_manager pull_detector session_manager led_logic accel_detector led_effects ambient_fx roulette duel vote feel
TESTS := test_main test_color test_utf8 test_config test_sensor test_session test_led test_accel test_effects test_ambient test_roulette test_duel test_vote test_feel

SRCS := $(addprefix $(SRC_DIR)/,$(addsuffix .cpp,$(CORE))) $(addsuffix .cpp,$(TESTS))

run: host_tests
	./host_tests

host_tests: $(SRCS) $(wildcard $(SRC_DIR)/*.h) $(wildcard *.h)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS)

# Effekt-Vorschau der Web-App gegen die Firmware (braucht node)
parity: ambient_dump
	./ambient_dump | node ambient_parity.js

ambient_dump: ambient_dump.cpp $(addprefix $(SRC_DIR)/,ambient_fx.cpp led_effects.cpp color_math.cpp) $(wildcard $(SRC_DIR)/*.h)
	$(CXX) $(CXXFLAGS) -o $@ $(filter %.cpp,$^)

clean:
	rm -f host_tests ambient_dump

.PHONY: run parity clean
