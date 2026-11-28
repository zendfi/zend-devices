// Pay-to-wash on an Arduino Uno (or Nano, Mega): the Uno has no network, so it talks to Zend
// through a bridge on its serial port: a Raspberry Pi over USB (python/zend_bridge.py) or an
// ESP32 / ESP8266 running examples/SerialBridge. The bridge checks every payment before the Uno
// hears about it.
//
// Parts: Uno, SSD1306 128x64 I2C OLED (A4 SDA, A5 SCL), relay on pin 7, button on pin 2 to GND.
// Libraries: Zend, U8g2, QRCode (ricmoo). Uses about 1.4 KB of the Uno's 2 KB RAM.
//
// The owner sets {"price_ngn": 500, "minutes": 30} in the Zend app (Settings → Devices) and can
// send a "free_cycle" command.
#include <U8g2lib.h>
#include <Wire.h>
#include <qrcode.h>
#include <ZendSerial.h>

const int BUTTON = 2, RELAY = 7;

U8G2_SSD1306_128X64_NONAME_1_HW_I2C oled(U8G2_R0);  // page mode: 128-byte buffer
ZendSerial zend;

long priceNgn = 500;
long washMinutes = 30;
char waitingFor[12] = "";    // reference of the request on screen
char qrUrl[64] = "";         // link to draw, empty when none
char status1[22] = "Starting...", status2[22] = "";
unsigned long washUntil = 0;

void show(const char* a, const char* b = "") {
  strncpy(status1, a, sizeof status1 - 1);
  strncpy(status2, b, sizeof status2 - 1);
  qrUrl[0] = 0;
  oled.firstPage();
  do {
    oled.setFont(u8g2_font_6x10_tf);
    oled.drawStr(0, 28, status1);
    oled.drawStr(0, 44, status2);
  } while (oled.nextPage());
}

void drawQr() {
  QRCode qr;
  uint8_t data[qrcode_getBufferSize(3)];  // version 3 fits a Zend payment link
  if (qrcode_initText(&qr, data, 3, ECC_LOW, qrUrl) < 0) return show("Link too long");
  oled.firstPage();
  do {
    for (uint8_t y = 0; y < qr.size; y++)
      for (uint8_t x = 0; x < qr.size; x++)
        if (qrcode_getModule(&qr, x, y)) oled.drawBox(2 + x * 2, 2 + y * 2, 2, 2);
    oled.setFont(u8g2_font_6x10_tf);
    oled.drawStr(68, 28, "Scan to");
    oled.drawStr(68, 40, "pay with");
    oled.drawStr(68, 52, "Zend");
  } while (oled.nextPage());
}

void idle() {
  char a[22];
  snprintf(a, sizeof a, "N%ld for %ld min", priceNgn, washMinutes);
  show("Press to start", a);
}

void startWash() {
  digitalWrite(RELAY, HIGH);
  washUntil = millis() + (unsigned long)washMinutes * 60000UL;
  char b[22];
  snprintf(b, sizeof b, "%ld minutes", washMinutes);
  show("Washing.", b);
}

// ── What the bridge tells us ──
void onReady(const char*) { zend.requestConfig(); idle(); }
void onOffline() { show("No connection", "Trying again..."); }
void onConfig(const char* key, const char* value) {
  if (!strcmp(key, "price_ngn")) priceNgn = atol(value);
  if (!strcmp(key, "minutes")) washMinutes = atol(value);
}
void onConfigDone() { if (!washUntil && !waitingFor[0]) idle(); }
void onQr(const char* ref, const char* url) {
  if (strcmp(ref, waitingFor)) return;
  strncpy(qrUrl, url, sizeof qrUrl - 1);
  drawQr();
}
void onError(const char*, const char* message) { waitingFor[0] = 0; show("Try again", message); }
void onPaid(const char* ref, long, const char*, bool) {
  if (strcmp(ref, waitingFor)) return;  // only the payment on screen
  waitingFor[0] = 0;
  startWash();
}
void onCommand(const char* id, const char* name, const char*) {
  if (!strcmp(name, "free_cycle") && !washUntil) { startWash(); zend.ack(id, true); }
  else zend.ack(id, false, washUntil ? "Already washing" : "Unknown command");
}

void setup() {
  pinMode(BUTTON, INPUT_PULLUP);
  pinMode(RELAY, OUTPUT);
  oled.begin();
  Serial.begin(9600);  // to the bridge (USB to a Pi, or pins 0/1 to an ESP32)
  zend.begin(Serial);
  zend.onReady(onReady);
  zend.onOffline(onOffline);
  zend.onConfig(onConfig);
  zend.onConfigDone(onConfigDone);
  zend.onQr(onQr);
  zend.onError(onError);
  zend.onPaid(onPaid);
  zend.onCommand(onCommand);
  show("Waiting for", "the bridge...");
  zend.hello();
}

void loop() {
  zend.loop();
  if (washUntil && millis() > washUntil) {
    digitalWrite(RELAY, LOW);
    washUntil = 0;
    idle();
  }
  if (!washUntil && !waitingFor[0] && digitalRead(BUTTON) == LOW) {
    snprintf(waitingFor, sizeof waitingFor, "w%lu", millis() % 100000000UL);
    char note[24];
    snprintf(note, sizeof note, "Wash, %ld minutes", washMinutes);
    zend.pay(priceNgn, waitingFor, 0, note);
    show("Getting a code...");
    delay(300);  // debounce
  }
}
