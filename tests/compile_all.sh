#!/bin/bash
# Compiles the Arduino library's examples for every supported board.
#   tests/compile_all.sh                      # the full matrix
#   tests/compile_all.sh arduino:avr:uno=UnoPayToWash   # one board=example
# Needs arduino-cli with: arduino:avr arduino:renesas_uno arduino:samd arduino:esp32
# esp8266:esp8266 (and esp32:esp32 for plain ESP32 boards), plus the libraries
# ArduinoJson, WiFiNINA, QRCode, U8g2, Adafruit SSD1306.
A=${ARDUINO_CLI:-arduino-cli}
L="$(cd "$(dirname "$0")/../arduino/Zend" && pwd)"
ex=$L/examples
fail=0
c() {
  out=$($A compile --fqbn "$1" --library "$L" "$ex/$2" 2>&1)
  if [ $? -eq 0 ]; then
    echo "OK   $1 $2: $(echo "$out" | grep -oE 'Sketch uses [0-9]+ bytes \([0-9]+%\)|Global variables use [0-9]+ bytes \([0-9]+%\)' | tr '\n' ' ')"
  else
    echo "FAIL $1 $2"
    echo "$out" | grep -E "error" | head -10
    fail=1
  fi
}
targets=("$@")
if [ ${#targets[@]} -eq 0 ]; then
  targets=(
    arduino:avr:uno=UnoPayToWash arduino:avr:nano=UnoPayToWash arduino:avr:mega=UnoPayToWash
    arduino:renesas_uno:unor4wifi=HelloZend arduino:samd:mkrwifi1010=HelloZend arduino:samd:nano_33_iot=HelloZend
    esp8266:esp8266:nodemcuv2=HelloZend esp8266:esp8266:d1_mini=SerialBridge
    arduino:esp32:nano_nora=HelloZend arduino:esp32:nano_nora=SerialBridge
    arduino:esp32:nano_nora=PayToWash arduino:esp32:nano_nora=GymDoor
  )
fi
for t in "${targets[@]}"; do c "${t%%=*}" "${t#*=}"; done
exit $fail
