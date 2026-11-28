// The serial wire to the board, and somewhere to keep the event cursor, per bridge chip.
// Kept out of the .ino because Arduino's sketch preprocessor mishandles #if around globals.
#pragma once
#include <Arduino.h>

#if defined(ARDUINO_ARCH_ESP32)
#include <Preferences.h>
#include <WiFi.h>
static HardwareSerial& LINK = Serial2;
static Preferences prefs;
inline void linkBegin(long baud) { Serial2.begin(baud, SERIAL_8N1, 16, 17); }  // RX 16, TX 17
inline void cursorOpen() { prefs.begin("zend"); }
inline long cursorLoad() { return prefs.getLong("after", -1); }
inline void cursorSave(long v) { prefs.putLong("after", v); }
#elif defined(ARDUINO_ARCH_ESP8266)
#include <ESP8266WiFi.h>
#include <EEPROM.h>
#include <SoftwareSerial.h>
static SoftwareSerial LINK(D5, D6);  // RX D5, TX D6
inline void linkBegin(long baud) { LINK.begin(baud); }
inline void cursorOpen() { EEPROM.begin(8); }
inline long cursorLoad() { long v; EEPROM.get(0, v); return v == 0 || v == -1L ? -1 : v; }
inline void cursorSave(long v) { EEPROM.put(0, v); EEPROM.commit(); }
#else
#error "Flash this bridge onto an ESP32 or ESP8266."
#endif
