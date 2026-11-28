// Bridge for a board with no network (Arduino Uno, Nano, Mega…). Flash this onto an ESP32 or an
// ESP8266, wire it to the board's serial pins, and the board can use ZendSerial.h. The bridge
// holds the device key, checks every event, and passes only verified ones down the wire.
//
// Wiring (ESP32):   ESP32 GPIO17 (TX) → board RX (Uno pin 0)
//                   board TX (Uno pin 1) → 1 kΩ / 2 kΩ divider → ESP32 GPIO16 (RX)
//                   GND ↔ GND
//                   (the Uno sends 5 V; the ESP32 takes 3.3 V, hence the divider)
// Wiring (ESP8266): the same with D6 as TX and D5 as RX.
// Unplug the bridge wires while you upload to the Uno: pins 0 and 1 are also its USB serial.
//
// Pair first: `zend device pair "Laundry, machine 3"`, then paste the key and secret below.
#include "link.h"
#include <ZendBridge.h>

const char* WIFI_SSID = "your-wifi";
const char* WIFI_PASS = "your-password";
#define ZEND_DEVICE_KEY "zdevice_live_..."
#define ZEND_DEVICE_SECRET "zdsig_..."
const long LINK_BAUD = 9600;  // the board's ZendSerial speed

Zend zend(ZEND_DEVICE_KEY, ZEND_DEVICE_SECRET);
ZendBridge bridge(zend);

void setup() {
  Serial.begin(115200);  // USB, for your own debugging
  linkBegin(LINK_BAUD);
  cursorOpen();
  zend.setCursor(cursorLoad());  // a restart neither misses nor repeats events
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) delay(300);
  Serial.println("Bridge online");
  bridge.begin(LINK);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    LINK.print("OFFLINE\n");
    WiFi.reconnect();
    delay(3000);
    return;
  }
  long before = zend.cursor();
  bridge.loop(3);
  if (zend.cursor() != before) cursorSave(zend.cursor());
}
