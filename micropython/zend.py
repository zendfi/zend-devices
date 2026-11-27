# Zend for MicroPython (ESP32, Raspberry Pi Pico W).
#
#   import zend
#   z = zend.Zend(KEY, SECRET)
#   r = z.request(500, "wash-3")            # show r["url"] as a QR
#   e = z.next_event(wait=25)               # a verified event dict, or None
#
# Uses urequests and the built-in hashlib; HMAC is done here because MicroPython has no hmac.
import hashlib
import json

try:
    import urequests as requests
except ImportError:
    import requests

API = "https://api.usezend.app"


def _hex(b):
    return "".join("%02x" % x for x in b)


def hmac_sha256_hex(key, msg):
    key, msg = key.encode(), msg.encode()
    if len(key) > 64:
        key = hashlib.sha256(key).digest()
    key = key + b"\x00" * (64 - len(key))
    inner = hashlib.sha256(bytes(k ^ 0x36 for k in key) + msg).digest()
    return _hex(hashlib.sha256(bytes(k ^ 0x5C for k in key) + inner).digest())


def _same(a, b):
    if len(a) != len(b):
        return False
    d = 0
    for x, y in zip(a, b):
        d |= ord(x) ^ ord(y)
    return d == 0


def verify(secret, signed, sig, data_raw):
    if not _same(hmac_sha256_hex(secret, signed), sig):
        return False
    return _same(signed.split("|")[-1], _hex(hashlib.sha256(data_raw.encode()).digest()))


class Zend:
    def __init__(self, device_key, signing_secret, base_url=API):
        self.key, self.secret, self.base = device_key, signing_secret, base_url
        self.after = None  # store it in a file to survive restarts

    def _call(self, method, path, body=None):
        h = {"Authorization": "Bearer " + self.key, "Content-Type": "application/json"}
        r = requests.request(method, self.base + path, data=json.dumps(body) if body is not None else None, headers=h)
        try:
            j = r.json()
        finally:
            r.close()
        if r.status_code != 200:
            raise OSError(j.get("message", "Request failed"))
        return j

    def request(self, amount_ngn, reference=None, note=None, expires_in_secs=900, pass_secs=None):
        b = {"amount_ngn": amount_ngn, "expires_in_secs": expires_in_secs}
        if reference:
            b["reference"] = reference
        if note:
            b["note"] = note
        if pass_secs:
            b["pass_secs"] = pass_secs
        return self._call("POST", "/api/v1/device/requests", b)

    def config(self):
        return self._call("GET", "/api/v1/device/config")["config"]

    def checkin(self, reference=None, note=None):
        return self._call("POST", "/api/v1/device/checkins", {"reference": reference, "note": note})

    def has_pass(self, person):
        return self._call("GET", "/api/v1/device/passes/" + person)

    def ack(self, command_id, ok, message=None):
        return self._call("POST", "/api/v1/device/commands/%s/ack" % command_id, {"ok": ok, "message": message})

    def alert(self, message):
        return self._call("POST", "/api/v1/device/alerts", {"message": message})

    def reading(self, label, value=None, unit=None, reference=None):
        return self._call("POST", "/api/v1/device/readings", {"label": label, "value": value, "unit": unit, "reference": reference})

    def next_event(self, wait=25):
        path = "/api/v1/device/events?wait=%d" % wait
        if self.after is not None:
            path += "&after=%d" % self.after
        j = self._call("GET", path)
        for e in j["events"]:
            self.after = e["seq"]
            raw = e.get("data_raw")
            if raw is not None and verify(self.secret, e["signed"], e["sig"], raw):
                d = json.loads(raw)
                d["type"], d["seq"] = e["type"], e["seq"]
                return d
        self.after = j["next"]
        return None

    # Kept for older sketches: the next verified event of any type.
    paid = next_event
