// The smallest Zend device, for any Wi-Fi board the library supports: ESP32, ESP8266 (NodeMCU,
// Wemos D1 mini), Arduino UNO R4 WiFi, MKR WiFi 1010, Nano 33 IoT, Nano RP2040 Connect.
//
// Press the button: it asks for ₦100 and prints the payment link (open it, or turn it into a QR).
// When it's paid, the LED lights for 10 seconds. Open the Serial Monitor at 115200.
//
// Pair first: `zend device pair "Hello box"`, then paste the key and secret below.
#if defined(ARDUINO_ARCH_ESP32)
#include <WiFi.h>
#elif defined(ARDUINO_ARCH_ESP8266)
#include <ESP8266WiFi.h>
#elif defined(ARDUINO_UNOR4_WIFI)
#include <WiFiS3.h>
#else
#include <WiFiNINA.h>
#endif
#include <Zend.h>

const char* WIFI_SSID = "your-wifi";
const char* WIFI_PASS = "your-password";
#define ZEND_DEVICE_KEY "zdevice_live_..."
#define ZEND_DEVICE_SECRET "zdsig_..."

const int BUTTON = 2;  // to GND when pressed
const int LED = LED_BUILTIN;

Zend zend(ZEND_DEVICE_KEY, ZEND_DEVICE_SECRET);
String waitingFor;
unsigned long ledOffAt = 0;

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON, INPUT_PULLUP);
  pinMode(LED, OUTPUT);
  Serial.print("Connecting to Wi-Fi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');
  }
  Serial.println(" connected. Press the button.");
}

void loop() {
  if (ledOffAt && millis() > ledOffAt) {
    digitalWrite(LED, LOW);
    ledOffAt = 0;
  }
  if (digitalRead(BUTTON) == LOW && waitingFor.length() == 0) {
    waitingFor = "hello-" + String(millis());
    ZendRequest r = zend.request(100, waitingFor, "Hello from a board");
    if (r.ok) {
      Serial.println("Pay " + r.amountLabel + ": " + r.url);
    } else {
      Serial.println("Couldn't ask: " + r.error);
      waitingFor = "";
    }
  }
  ZendEvent e;
  if (zend.next(e, 5)) {
    Serial.println("Event: " + e.type + " " + e.reference);
    if (e.type == "payment.received" && e.reference == waitingFor) {
      waitingFor = "";
      digitalWrite(LED, HIGH);
      ledOffAt = millis() + 10000;
      Serial.println("Paid. Thank you!");
    }
  } else if (zend.lastStatus() < 0 && zend.lastStatus() != -2) {
    Serial.println("Can't reach Zend (" + String(zend.lastStatus()) + ")");
    delay(2000);
  }
}
