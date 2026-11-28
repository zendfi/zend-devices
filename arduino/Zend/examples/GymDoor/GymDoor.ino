// Gym door: members check in with Zend. A day pass costs ₦1,500; someone with a pass walks in.
// ESP32 + OLED + door relay + two buttons ("Check in", "Buy a day pass").
//
// Check-ins and passes work across every device in the same group, so the front door and the
// pool door share passes. Libraries: Zend, ArduinoJson, Adafruit SSD1306. QR codes use the
// ESP32 core's own encoder.
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <WiFi.h>
#include <qrcode.h>  // the ESP32 core's esp_qrcode
#include <Zend.h>

#define WIFI_SSID "your-wifi"
#define WIFI_PASS "your-password"
#define ZEND_DEVICE_KEY "zdevice_live_..."
#define ZEND_DEVICE_SECRET "zdsig_..."

const int CHECKIN_BTN = 0, BUY_BTN = 4, DOOR = 26;
const long DAY = 24L * 3600;

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
Zend zend(ZEND_DEVICE_KEY, ZEND_DEVICE_SECRET);
Preferences prefs;

void text(const String& a, const String& b = "") {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 20);
  oled.println(a);
  oled.println(b);
  oled.display();
}

static String qrCaption;
static void drawQr(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  oled.clearDisplay();
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (esp_qrcode_get_module(q, x, y)) oled.fillRect(x * 2, y * 2, 2, 2, SSD1306_WHITE);
  oled.setCursor(76, 28);
  oled.println(qrCaption);
  oled.display();
}

void qr(const String& url, const String& caption) {
  qrCaption = caption;
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = drawQr;
  cfg.max_qrcode_version = 4;
  esp_qrcode_generate(&cfg, url.c_str());
}

void openDoor(const String& who) {
  text("Welcome" + (who.length() ? ", " + who : String("")));
  digitalWrite(DOOR, HIGH);
  delay(4000);
  digitalWrite(DOOR, LOW);
  text("Check in", "or buy a day pass");
}

void setup() {
  pinMode(CHECKIN_BTN, INPUT_PULLUP);
  pinMode(BUY_BTN, INPUT_PULLUP);
  pinMode(DOOR, OUTPUT);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) delay(300);
  prefs.begin("zend");
  zend.setCursor(prefs.getLong("after", -1));
  text("Check in", "or buy a day pass");
}

void loop() {
  if (digitalRead(CHECKIN_BTN) == LOW) {
    ZendRequest c = zend.checkin("door", "Front door");
    if (c.ok) qr(c.url, "Check in"); else text(c.error);
  }
  if (digitalRead(BUY_BTN) == LOW) {
    ZendRequest r = zend.request(1500, "daypass", "Day pass", 900, DAY);
    if (r.ok) qr(r.url, "Day pass"); else text(r.error);
  }
  ZendEvent e;
  if (zend.next(e, 5)) {
    prefs.putLong("after", zend.cursor());
    if (e.type == "checkin") {
      if (e.passValidUntil.length()) openDoor(e.name);
      else text("No pass yet", "Press Buy a day pass");
    } else if (e.type == "payment.received" && e.reference == "daypass") {
      openDoor("");  // the pass is now on their Zend for 24 hours
    }
  }
}
