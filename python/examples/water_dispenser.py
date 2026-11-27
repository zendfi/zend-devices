"""Water dispenser on a Raspberry Pi: ₦100 for 20 litres. Shows the QR in the terminal (or on a
small HDMI screen), runs the pump on GPIO 17 once paid.

    pip install qrcode gpiozero
    export ZEND_DEVICE_KEY=zdevice_live_... ZEND_DEVICE_SECRET=zdsig_...
    python3 water_dispenser.py
"""
import time
import uuid

import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

import qrcode
from zend_device import ZendDevice

try:
    from gpiozero import OutputDevice
    pump = OutputDevice(17)
except Exception:  # not on a Pi: print instead
    class _Pump:
        def on(self): print("pump ON")
        def off(self): print("pump OFF")
    pump = _Pump()

PRICE_NGN, SECONDS_PER_20L = 100, 90
zend = ZendDevice.from_env(cursor_file="/var/tmp/zend-water.cursor")

while True:
    ref = "water-" + uuid.uuid4().hex[:8]
    r = zend.request(PRICE_NGN, reference=ref, note="20 litres")
    q = qrcode.QRCode(border=1)
    q.add_data(r["url"])
    q.print_ascii(invert=True)
    print("Scan to pay %s" % r["amount_label"])
    for p in zend.payments():
        if p["reference"] == ref:
            print("Paid. Filling...")
            pump.on()
            time.sleep(SECONDS_PER_20L)
            pump.off()
            break
