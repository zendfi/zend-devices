"""End-to-end test of python/zend_bridge.py: a fake Zend API with real signatures, and a virtual
serial pair standing in for the Uno. Checks the board gets QR/PAID/CMD/CFG/IN lines, a tampered
event is dropped, and the board's requests reach the API."""
import hashlib, hmac, json, os, pty, select, sys, threading, time
from http.server import BaseHTTPRequestHandler, HTTPServer

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "python"))
SECRET, DEV = "zdsig_test", "11111111-2222-3333-4444-555555555555"
seen, events, lock = [], [], threading.Condition()


def mk(seq, kind, data, tamper=False):
    raw = json.dumps(data, separators=(",", ":"), sort_keys=True)
    line = "zdev1|%s|%d|%s|%s|%s|%s|%d|%s" % (DEV, seq, kind, data.get("request_id", ""), data.get("amount_kobo", ""),
                                             str(data.get("reference", "")).replace("|", "/"), 1800000000,
                                             hashlib.sha256(raw.encode()).hexdigest())
    sig = hmac.new(SECRET.encode(), line.encode(), hashlib.sha256).hexdigest()
    if tamper:
        raw = raw.replace("50000", "99999")  # data changed after signing
    return {"seq": seq, "type": kind, "data": json.loads(raw), "data_raw": raw, "signed": line, "sig": sig}


class API(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def reply(self, obj, code=200):
        b = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("content-type", "application/json")
        self.send_header("content-length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        seen.append(("GET", self.path, None))
        if self.path.startswith("/api/v1/device/me"):
            return self.reply({"name": "Laundry 3"})
        if self.path.startswith("/api/v1/device/config"):
            return self.reply({"config": {"price_ngn": 600, "minutes": 25}})
        if self.path.startswith("/api/v1/device/passes/"):
            return self.reply({"valid": True})
        if self.path.startswith("/api/v1/device/events"):
            with lock:
                lock.wait_for(lambda: events, timeout=1.5)
                out = list(events)
                events.clear()
            return self.reply({"events": out, "next": out[-1]["seq"] if out else 0})
        self.reply({}, 404)

    def do_POST(self):
        n = int(self.headers.get("content-length") or 0)
        b = json.loads(self.rfile.read(n) or b"{}")
        seen.append(("POST", self.path, b))
        if self.path == "/api/v1/device/requests":
            return self.reply({"id": "zl_x", "url": "https://app.usezend.app/a/zl_x", "amount_label": "N%d" % b["amount_ngn"]})
        if self.path == "/api/v1/device/checkins":
            return self.reply({"id": "c1", "url": "https://zdfi.me/device-checkin/abc"})
        if self.path == "/api/v1/device/readings":
            return self.reply({"reading": {"id": 7}})
        self.reply({"ok": True})


srv = HTTPServer(("127.0.0.1", 0), API)
threading.Thread(target=srv.serve_forever, daemon=True).start()

import zend_bridge, zend_device  # noqa: E402

master, slave = pty.openpty()
dev = zend_device.ZendDevice("zdevice_live_x", SECRET, "http://127.0.0.1:%d" % srv.server_port)
dev.after = 0
br = zend_bridge.Bridge(dev, os.ttyname(slave), 9600)
_sleep = time.sleep
zend_bridge.time.sleep = lambda s: None if s == 2 else _sleep(s)  # skip the Uno reset wait
threading.Thread(target=br.run, daemon=True).start()

buf = b""


def board_lines(want, timeout=5):
    global buf
    end, got = time.time() + timeout, []
    while time.time() < end and len(got) < want:
        r, _, _ = select.select([master], [], [], 0.2)
        if r:
            buf += os.read(master, 1024)
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            got.append(l.decode())
    return got


def board_send(s):
    os.write(master, (s + "\n").encode())


ok = True


def check(name, cond):
    global ok
    print(("PASS " if cond else "FAIL ") + name)
    ok &= bool(cond)


check("READY on start", board_lines(1) == ["READY Laundry_3"])
board_send("PAY 500 w123 0 Wash, 30 minutes")
check("QR for a payment", board_lines(1) == ["QR w123 https://app.usezend.app/a/zl_x"])
check("request reached Zend", any(s[1] == "/api/v1/device/requests" and s[2]["amount_ngn"] == 500 and s[2]["reference"] == "w123"
                                  and s[2]["note"] == "Wash, 30 minutes" for s in seen if s[0] == "POST"))
board_send("CONFIG")
check("config lines", board_lines(3) == ["CFG price_ngn 600", "CFG minutes 25", "CFGEND"])
board_send("PASS zp_abc")
check("pass check", board_lines(1) == ["PASS zp_abc 1"])
board_send("READ weight 42.5 farmer-1 kg")
check("reading answered", board_lines(1) == ["OK 7"])
board_send("CHECKIN door Front door")
check("check-in QR", board_lines(1) == ["QR door https://zdfi.me/device-checkin/abc"])
with lock:
    pay = {"request_id": "zl_x", "amount_kobo": 50000, "reference": "w123", "person": "zp_abc", "pass_valid_until": None}
    events.append(mk(1, "payment.received", pay, tamper=True))
    events.append(mk(2, "payment.received", pay))
    events.append(mk(3, "command", {"command_id": "cmd1", "name": "free_cycle", "args": {}}))
    events.append(mk(4, "checkin", {"request_id": "c1", "reference": "door", "person": "zp_abc", "name": "Tobi Ade",
                                    "pass_valid_until": "2027-01-01T00:00:00Z"}))
    lock.notify_all()
lines = board_lines(3, timeout=8)
check("tampered payment dropped, real one passed", lines[:1] == ["PAID w123 50000 zp_abc 0"])
check("command passed", "CMD cmd1 free_cycle {}" in lines)
check("check-in with name and pass", "IN door zp_abc 1 Tobi Ade" in lines)
check("only one PAID line", len(lines) == 3 and sum(l.startswith("PAID") for l in lines) == 1)
board_send("ACK cmd1 1")
check("ack answered", board_lines(1) == ["OK ACK"])
check("ack reached Zend", any(s[1] == "/api/v1/device/commands/cmd1/ack" and s[2]["ok"] is True for s in seen if s[0] == "POST"))
print("ALL OK" if ok else "SOME FAILED")
os._exit(0 if ok else 1)
