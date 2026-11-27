"""Zend for Raspberry Pi and other Linux boards.

    from zend_device import ZendDevice
    zend = ZendDevice.from_env(cursor_file="/var/tmp/zend.cursor")   # ZEND_DEVICE_KEY, ZEND_DEVICE_SECRET
    r = zend.request(500, reference="wash-3")    # ₦500; show r["url"] as a QR
    for e in zend.listen():                      # verified events, forever
        if e["type"] == "payment.received" and e["reference"] == "wash-3": start_machine()
        if e["type"] == "command": run(e["name"]); zend.ack(e["command_id"], True)
        if e["type"] == "config.updated": apply(e["config"])

Standard library only (Python 3.8+). Every event's signature and data hash are checked before it's
returned, and its values come from the signed data.
"""
import hashlib
import hmac
import json
import os
import time
import urllib.error
import urllib.parse
import urllib.request

API = "https://api.usezend.app"


class ZendError(Exception):
    def __init__(self, code, message, status=0):
        super().__init__(message)
        self.code, self.status = code, status


def verify(secret, signed, sig, data_raw=None):
    """HMAC-SHA256(secret, signed) == sig in constant time, and the last field of `signed` is
    sha256(data_raw) when data_raw is given."""
    want = hmac.new(secret.encode(), signed.encode(), hashlib.sha256).hexdigest()
    if not hmac.compare_digest(want, sig or ""):
        return False
    if data_raw is None:
        return True
    return hmac.compare_digest(signed.rsplit("|", 1)[-1], hashlib.sha256(data_raw.encode()).hexdigest())


class ZendDevice:
    def __init__(self, device_key, signing_secret, base_url=API, cursor_file=None):
        self.key, self.secret, self.base = device_key, signing_secret, base_url.rstrip("/")
        self.cursor_file = cursor_file
        self.after = None
        if cursor_file and os.path.exists(cursor_file):
            self.after = int(open(cursor_file).read().strip() or 0)

    @classmethod
    def from_env(cls, cursor_file=None):
        return cls(os.environ["ZEND_DEVICE_KEY"], os.environ["ZEND_DEVICE_SECRET"],
                   os.environ.get("ZEND_API", API), cursor_file or os.environ.get("ZEND_CURSOR_FILE"))

    def _call(self, method, path, body=None, timeout=15):
        req = urllib.request.Request(self.base + path, method=method,
                                     data=json.dumps(body).encode() if body is not None else None,
                                     headers={"Authorization": "Bearer " + self.key, "Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return json.loads(r.read() or b"{}")
        except urllib.error.HTTPError as e:
            j = json.loads(e.read() or b"{}")
            raise ZendError(j.get("error", "HTTP_%d" % e.code), j.get("message", "Request failed"), e.code)

    # ── Who am I, and my settings ──
    def me(self):
        return self._call("GET", "/api/v1/device/me")

    def config(self):
        """Settings from the owner (group settings with the device's own on top)."""
        return self._call("GET", "/api/v1/device/config")["config"]

    # ── Payments ──
    def request(self, amount_ngn, reference=None, note=None, expires_in_secs=900, pass_secs=None):
        """One-time payment request in the owner's name. With pass_secs, paying buys a pass."""
        body = {"amount_ngn": amount_ngn, "expires_in_secs": expires_in_secs}
        if reference: body["reference"] = reference
        if note: body["note"] = note
        if pass_secs: body["pass_secs"] = pass_secs
        return self._call("POST", "/api/v1/device/requests", body)

    def status(self, request_id):
        return self._call("GET", "/api/v1/device/requests/" + request_id)["status"]

    def cancel(self, request_id):
        return self._call("POST", "/api/v1/device/requests/%s/cancel" % request_id, {})

    # ── Check-in and passes ──
    def checkin(self, reference=None, note=None):
        """A code to show as a QR; the person scans it with Zend and you hear `checkin`."""
        return self._call("POST", "/api/v1/device/checkins", {"reference": reference, "note": note})

    def has_pass(self, person):
        """{valid, valid_until} for a person id (zp_…) seen on a checkin or payment."""
        return self._call("GET", "/api/v1/device/passes/" + urllib.parse.quote(person))

    # ── Commands, alerts, readings ──
    def ack(self, command_id, ok, message=None):
        return self._call("POST", "/api/v1/device/commands/%s/ack" % command_id, {"ok": ok, "message": message})

    def alert(self, message):
        """A push to the owner and the group's staff, up to 10 an hour."""
        return self._call("POST", "/api/v1/device/alerts", {"message": message})

    def reading(self, label, value=None, unit=None, data=None, reference=None):
        """A reading Zend signs into a hash chain; returns its receipt."""
        return self._call("POST", "/api/v1/device/readings",
                          {"label": label, "value": value, "unit": unit, "data": data, "reference": reference})

    # ── Events ──
    def _save(self):
        if self.cursor_file:
            with open(self.cursor_file + ".tmp", "w") as f:
                f.write(str(self.after))
            os.replace(self.cursor_file + ".tmp", self.cursor_file)

    def events(self, wait=25):
        """The next batch of verified events (may be empty). Anything that fails a check is skipped."""
        path = "/api/v1/device/events?wait=%d" % max(0, min(30, wait))
        if self.after is not None:
            path += "&after=%d" % self.after
        r = self._call("GET", path, timeout=wait + 10)
        out = []
        for e in r["events"]:
            raw = e.get("data_raw")
            if raw is not None and verify(self.secret, e["signed"], e["sig"], raw):
                out.append(dict(json.loads(raw), seq=e["seq"], type=e["type"]))
        self.after = r["next"]
        self._save()
        return out

    def listen(self):
        """Yields every verified event, reconnecting after network errors."""
        backoff = 1
        while True:
            try:
                for e in self.events():
                    yield e
                backoff = 1
            except (ZendError, OSError) as err:
                if isinstance(err, ZendError) and err.status in (401, 403):
                    raise
                time.sleep(backoff)
                backoff = min(backoff * 2, 60)

    def payments(self):
        """Yields every verified `payment.received`."""
        for e in self.listen():
            if e["type"] == "payment.received":
                yield e
