"""Bridge for boards with no network (Arduino Uno, Nano, Mega…): plug the board into a Raspberry
Pi by USB (or wire it to the Pi's serial pins), and this passes requests up to Zend and verified
events down to the board, as short lines. The board uses the ZendSerial Arduino library.

    export ZEND_DEVICE_KEY=zdevice_live_... ZEND_DEVICE_SECRET=zdsig_...
    python3 zend_bridge.py /dev/ttyACM0 9600

Standard library only. The Pi holds the device key and checks every event's signature; the board
never sees keys. Keep both in the same box.
"""
import json
import os
import select
import sys
import termios
import threading
import time
import tty

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from zend_device import ZendDevice, ZendError  # noqa: E402

BAUDS = {9600: termios.B9600, 19200: termios.B19200, 38400: termios.B38400, 57600: termios.B57600, 115200: termios.B115200}


def word(v):
    """One field on the wire: no spaces, "-" when empty."""
    v = "" if v is None else str(v)
    return "-" if not v else v.replace(" ", "_").replace("\n", "_").replace("\r", "_")


def flat(v):
    return ("" if v is None else str(v)).replace("\n", " ").replace("\r", " ")


def take(rest):
    rest = rest.strip()
    head, _, tail = rest.partition(" ")
    return ("" if head == "-" else head), tail


class Bridge:
    def __init__(self, zend, port, baud=9600):
        self.zend = zend
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
        attrs = termios.tcgetattr(self.fd)
        tty.setraw(self.fd)
        attrs = termios.tcgetattr(self.fd)
        attrs[4] = attrs[5] = BAUDS[baud]
        attrs[2] |= termios.CLOCAL | termios.CREAD
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        self.lock = threading.Lock()
        self.buf = b""

    def send(self, line):
        with self.lock:
            os.write(self.fd, (line + "\n").encode("utf-8", "replace"))

    def send_config(self, config):
        for k, v in (config or {}).items():
            self.send("CFG %s %s" % (word(k), flat(v if isinstance(v, str) else json.dumps(v, separators=(",", ":")))))
        self.send("CFGEND")

    def handle(self, line):
        kind, rest = take(line)
        try:
            if kind == "PAY":
                amount, rest = take(rest)
                ref, rest = take(rest)
                pass_secs, note = take(rest)
                r = self.zend.request(float(amount), reference=ref or None, note=note.strip() or None,
                                      pass_secs=int(pass_secs or 0) or None)
                self.send("QR %s %s" % (word(ref), r["url"]))
            elif kind == "CHECKIN":
                ref, note = take(rest)
                r = self.zend.checkin(reference=ref or None, note=note.strip() or None)
                self.send("QR %s %s" % (word(ref), r["url"]))
            elif kind == "ACK":
                cid, rest = take(rest)
                ok, msg = take(rest)
                self.zend.ack(cid, ok == "1", msg.strip() or None)
                self.send("OK ACK")
            elif kind == "ALERT":
                self.zend.alert(rest.strip())
                self.send("OK ALERT")
            elif kind == "READ":
                label, rest = take(rest)
                value, rest = take(rest)
                ref, rest = take(rest)
                unit, _ = take(rest)
                r = self.zend.reading(label, value=float(value), unit=unit or None, reference=ref or None)
                self.send("OK %s" % r["reading"]["id"])
            elif kind == "PASS":
                person, _ = take(rest)
                self.send("PASS %s %s" % (word(person), "1" if self.zend.has_pass(person)["valid"] else "0"))
            elif kind == "CONFIG":
                self.send_config(self.zend.config())
            elif kind == "HELLO":
                self.send("READY %s" % word(self.zend.me()["name"]))
            elif kind:
                self.send("ERR %s Unknown request" % word(kind))
        except (ZendError, OSError, ValueError, KeyError) as e:
            ref = ""
            if kind in ("PAY", "CHECKIN"):
                parts = line.split(" ")
                ref = parts[2] if kind == "PAY" and len(parts) > 2 else parts[1] if len(parts) > 1 else ""
            self.send("ERR %s %s" % (word(ref or kind), flat(getattr(e, "args", ["That didn't go through. Try again."])[0])))

    def read_board(self):
        """Lines from the board, forever (a thread)."""
        while True:
            r, _, _ = select.select([self.fd], [], [], 1)
            if not r:
                continue
            self.buf += os.read(self.fd, 256)
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace").strip()
                if line:
                    self.handle(line)
            if len(self.buf) > 512:
                self.buf = b""  # a line that long isn't from ZendSerial

    def run(self):
        threading.Thread(target=self.read_board, daemon=True).start()
        time.sleep(2)  # an Uno restarts when the port opens
        try:
            self.send("READY %s" % word(self.zend.me()["name"]))
        except (ZendError, OSError):
            self.send("OFFLINE")
        for e in self.zend.listen():
            t = e["type"]
            has_pass = "1" if e.get("pass_valid_until") else "0"
            if t == "payment.received":
                self.send("PAID %s %s %s %s" % (word(e.get("reference")), e.get("amount_kobo", 0), word(e.get("person")), has_pass))
            elif t == "checkin":
                self.send("IN %s %s %s %s" % (word(e.get("reference")), word(e.get("person")), has_pass, flat(e.get("name") or "")))
            elif t == "command":
                self.send("CMD %s %s %s" % (word(e.get("command_id")), word(e.get("name")), json.dumps(e.get("args") or {}, separators=(",", ":"))))
            elif t == "config.updated":
                self.send_config(e.get("config"))
            elif t == "test":
                self.send("TEST")


if __name__ == "__main__":
    port = sys.argv[1] if len(sys.argv) > 1 else "/dev/ttyACM0"
    baud = int(sys.argv[2]) if len(sys.argv) > 2 else 9600
    Bridge(ZendDevice.from_env(cursor_file=os.environ.get("ZEND_CURSOR_FILE", "/var/tmp/zend-bridge.cursor")), port, baud).run()
