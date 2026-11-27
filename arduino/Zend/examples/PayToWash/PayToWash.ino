// Pay-to-wash: press the button, the screen shows a QR for ₦500, the relay runs for 30 minutes
// once it's paid. ESP32 + SSD1306 128x64 OLED + a relay + a button.
//
// Libraries: Zend, ArduinoJson, Adafruit SSD1306, Adafruit GFX, QRCode (ricmoo).
// Pair first on a laptop: `zend device pair "Laundry, machine 3" --hardware esp32`, then paste
// the key and secret from ~/.zend/devices/laundry-machine-3.json below (or load them from NVS).
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <WiFi.h>
#include <qrcode.h>
#include <Zend.h>

#define WIFI_SSID "your-wifi"
#define WIFI_PASS "your-password"
#define ZEND_DEVICE_KEY "zdevice_live_..."
#define ZEND_DEVICE_SECRET "zdsig_..."

const int BUTTON = 0, RELAY = 26;
// Defaults; the owner changes them in the Zend app (Settings → Devices → Settings):
//   {"price_ngn": 500, "minutes": 30}
float priceNgn = 500;
unsigned long washMinutes = 30;

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
Zend zend(ZEND_DEVICE_KEY, ZEND_DEVICE_SECRET);
Preferences prefs;
String waitingFor;  // reference of the request on screen
unsigned long washUntil = 0;

void text(const String& a, const String& b = "") {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 20);
  oled.setTextSize(1);
  oled.println(a);
  oled.println(b);
  oled.display();
}

void showQr(const String& url, const String& label) {
  QRCode qr;
  uint8_t data[qrcode_getBufferSize(4)];
  qrcode_initText(&qr, data, 4, ECC_LOW, url.c_str());
  oled.clearDisplay();
  for (uint8_t y = 0; y < qr.size; y++)
    for (uint8_t x = 0; x < qr.size; x++)
      if (qrcode_getModule(&qr, x, y)) oled.fillRect(2 + x * 2, 2 + y * 2, 2, 2, SSD1306_WHITE);
  oled.setCursor(72, 20);
  oled.println("Scan to");
  oled.setCursor(72, 32);
  oled.println("pay " + label);
  oled.display();
}

void setup() {
  pinMode(BUTTON, INPUT_PULLUP);
  pinMode(RELAY, OUTPUT);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  text("Connecting...");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) delay(300);
  prefs.begin("zend");
  zend.setCursor(prefs.getLong("after", -1));  // a restart neither misses nor repeats a payment
  JsonDocument cfg;
  if (zend.config(cfg)) applySettings(cfg.as<JsonObjectConst>());
  idle();
}

void idle() { text("Press to start", String((int)priceNgn) + " Naira, " + String(washMinutes) + " min"); }

void applySettings(JsonObjectConst c) {
  if (c["price_ngn"].is<float>()) priceNgn = c["price_ngn"];
  if (c["minutes"].is<int>()) washMinutes = c["minutes"];
}

void startWash() {
  digitalWrite(RELAY, HIGH);
  washUntil = millis() + washMinutes * 60UL * 1000;
  text("Washing.", String(washMinutes) + " minutes");
}

void loop() {
  if (washUntil && millis() > washUntil) {
    digitalWrite(RELAY, LOW);
    washUntil = 0;
    idle();
  }
  if (!washUntil && waitingFor.isEmpty() && digitalRead(BUTTON) == LOW) {
    waitingFor = "wash-" + String(esp_random() % 100000);
    ZendRequest r = zend.request(priceNgn, waitingFor, "Wash, " + String(washMinutes) + " minutes");
    if (r.ok) showQr(r.url, r.amountLabel);
    else { text(r.error); waitingFor = ""; delay(3000); }
  }
  ZendEvent e;
  if (zend.next(e, 5)) {  // short wait so the button stays responsive
    prefs.putLong("after", zend.cursor());
    if (e.type == "payment.received" && e.reference == waitingFor) {
      waitingFor = "";
      startWash();
    } else if (e.type == "config.updated") {
      applySettings(e.data["config"].as<JsonObjectConst>());
      if (!washUntil && waitingFor.isEmpty()) idle();
    } else if (e.type == "command") {
      // From the owner's phone: Settings → Devices → Send a command.
      if (e.data["name"] == "free_cycle" && !washUntil) { startWash(); zend.ack(e.commandId, true); }
      else zend.ack(e.commandId, false, washUntil ? "Already washing" : "Unknown command");
    }
  }
}
