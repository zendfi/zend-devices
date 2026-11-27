#include "Zend.h"

#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/md.h>

// The Mozilla CA bundle compiled into the ESP32 Arduino core.
extern const uint8_t x509_crt_bundle[] asm("_binary_x509_crt_bundle_start");

Zend::Zend(const char* deviceKey, const char* signingSecret, const char* baseUrl)
    : _key(deviceKey), _secret(signingSecret), _base(baseUrl) {}

static String toHex(const uint8_t* b, size_t n) {
  static const char* hex = "0123456789abcdef";
  String out;
  out.reserve(n * 2);
  for (size_t i = 0; i < n; i++) {
    out += hex[b[i] >> 4];
    out += hex[b[i] & 15];
  }
  return out;
}

String Zend::hmacHex(const String& secret, const String& line) {
  uint8_t mac[32];
  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_md_hmac_starts(&ctx, (const unsigned char*)secret.c_str(), secret.length());
  mbedtls_md_hmac_update(&ctx, (const unsigned char*)line.c_str(), line.length());
  mbedtls_md_hmac_finish(&ctx, mac);
  mbedtls_md_free(&ctx);
  return toHex(mac, 32);
}

String Zend::sha256Hex(const String& s) {
  uint8_t h[32];
  mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const unsigned char*)s.c_str(), s.length(), h);
  return toHex(h, 32);
}

static bool sameHex(const String& a, const String& b) {
  if (a.length() != b.length()) return false;
  uint8_t d = 0;
  for (size_t i = 0; i < a.length(); i++) d |= a[i] ^ b[i];
  return d == 0;  // constant time
}

int Zend::_call(const char* method, const String& path, const String& body, String& out, int timeoutMs) {
  WiFiClientSecure tls;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  tls.setCACertBundle(x509_crt_bundle, 0);
#else
  tls.setCACertBundle(x509_crt_bundle);
#endif
  HTTPClient http;
  http.setTimeout(timeoutMs);
  if (!http.begin(tls, _base + path)) return -1;
  http.addHeader("Authorization", "Bearer " + _key);
  http.addHeader("Content-Type", "application/json");
  int code = body.length() ? http.sendRequest(method, body) : http.sendRequest(method);
  out = code > 0 ? http.getString() : "";
  http.end();
  return code;
}

bool Zend::_post(const String& path, JsonDocument& body) {
  String b, out;
  serializeJson(body, b);
  return _call("POST", path, b, out, 15000) == 200;
}

static ZendRequest toRequest(int code, const String& out) {
  ZendRequest r;
  JsonDocument a;
  if (deserializeJson(a, out)) {
    r.error = code > 0 ? "Bad answer from Zend" : "No connection";
    return r;
  }
  if (code != 200) {
    r.error = a["message"] | "That didn't go through. Try again.";
    return r;
  }
  r.ok = true;
  r.id = a["id"].as<String>();
  r.url = a["url"].as<String>();
  r.amountLabel = a["amount_label"] | "";
  return r;
}

ZendRequest Zend::request(float amountNgn, const String& reference, const String& note, long expiresInSecs, long passSecs) {
  JsonDocument q;
  q["amount_ngn"] = amountNgn;
  if (reference.length()) q["reference"] = reference;
  if (note.length()) q["note"] = note;
  q["expires_in_secs"] = expiresInSecs;
  if (passSecs > 0) q["pass_secs"] = passSecs;
  String body, out;
  serializeJson(q, body);
  int code = _call("POST", "/api/v1/device/requests", body, out, 15000);
  return toRequest(code, out);
}

ZendRequest Zend::checkin(const String& reference, const String& note) {
  JsonDocument q;
  if (reference.length()) q["reference"] = reference;
  if (note.length()) q["note"] = note;
  String body, out;
  serializeJson(q, body);
  int code = _call("POST", "/api/v1/device/checkins", body, out, 15000);
  return toRequest(code, out);
}

bool Zend::next(ZendEvent& e, int waitSecs) {
  if (waitSecs < 0) waitSecs = 0;
  if (waitSecs > 30) waitSecs = 30;
  String path = "/api/v1/device/events?wait=" + String(waitSecs);
  if (_after >= 0) path += "&after=" + String(_after);
  String out;
  if (_call("GET", path, "", out, (waitSecs + 10) * 1000) != 200) return false;
  JsonDocument a;
  if (deserializeJson(a, out)) return false;
  long next = a["next"] | _after;
  for (JsonObject ev : a["events"].as<JsonArray>()) {
    long seq = ev["seq"] | 0L;
    _after = seq;  // one event per call; the rest come on the next call at once
    String signedLine = ev["signed"].as<String>();
    String raw = ev["data_raw"] | "";
    int bar = signedLine.lastIndexOf('|');
    if (!raw.length() || bar < 0 || !sameHex(hmacHex(_secret, signedLine), ev["sig"].as<String>()) ||
        !sameHex(signedLine.substring(bar + 1), sha256Hex(raw))) {
      continue;  // never act on it
    }
    e.data.clear();
    if (deserializeJson(e.data, raw)) continue;
    e.seq = seq;
    e.type = ev["type"].as<String>();
    e.requestId = e.data["request_id"] | "";
    e.amountKobo = e.data["amount_kobo"] | 0L;
    e.reference = e.data["reference"] | "";
    e.method = e.data["method"] | "";
    e.person = e.data["person"] | "";
    e.name = e.data["name"] | "";
    e.passValidUntil = e.data["pass_valid_until"] | "";
    e.commandId = e.data["command_id"] | "";
    return true;
  }
  _after = next;
  return false;
}

bool Zend::config(JsonDocument& outDoc) {
  String out;
  if (_call("GET", "/api/v1/device/config", "", out, 10000) != 200) return false;
  JsonDocument a;
  if (deserializeJson(a, out)) return false;
  outDoc.set(a["config"]);
  return true;
}

bool Zend::hasPass(const String& person) {
  String out;
  if (_call("GET", "/api/v1/device/passes/" + person, "", out, 10000) != 200) return false;
  JsonDocument a;
  return !deserializeJson(a, out) && (a["valid"] | false);
}

bool Zend::ack(const String& commandId, bool ok, const String& message) {
  JsonDocument q;
  q["ok"] = ok;
  if (message.length()) q["message"] = message;
  return _post("/api/v1/device/commands/" + commandId + "/ack", q);
}

bool Zend::alert(const String& message) {
  JsonDocument q;
  q["message"] = message;
  return _post("/api/v1/device/alerts", q);
}

bool Zend::reading(const String& label, float value, const String& unit, const String& reference) {
  JsonDocument q;
  q["label"] = label;
  q["value"] = value;
  if (unit.length()) q["unit"] = unit;
  if (reference.length()) q["reference"] = reference;
  return _post("/api/v1/device/readings", q);
}

String Zend::status(const String& requestId) {
  String out;
  if (_call("GET", "/api/v1/device/requests/" + requestId, "", out, 10000) != 200) return "";
  JsonDocument a;
  if (deserializeJson(a, out)) return "";
  return a["status"].as<String>();
}

bool Zend::cancel(const String& requestId) {
  String out;
  return _call("POST", "/api/v1/device/requests/" + requestId + "/cancel", "{}", out, 10000) == 200;
}
