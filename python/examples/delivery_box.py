"""Delivery box on a Raspberry Pi: when the lid closes on a parcel, it sends a signed `delivered`
reading. A ZApp that runs the box gets it as `device.reading` and settles the hold that pays the
rider (see examples/zapp_settle_hold.mjs). If the box lies, the sender still has the wait after the
result to stop the payout.

    pip install gpiozero
    export ZEND_DEVICE_KEY=zdevice_live_... ZEND_DEVICE_SECRET=zdsig_...
    python3 delivery_box.py ORDER-118
"""
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from zend_device import ZendDevice

order = sys.argv[1] if len(sys.argv) > 1 else "ORDER-1"
zend = ZendDevice.from_env()

try:
    from gpiozero import Button, DistanceSensor
    lid, sensor = Button(27), DistanceSensor(echo=24, trigger=23)
    def parcel_inside():
        return lid.is_pressed and sensor.distance < 0.25
except Exception:  # not on a Pi: pretend after 5 seconds
    started = time.time()
    def parcel_inside():
        return time.time() - started > 5

print("Waiting for", order)
while not parcel_inside():
    time.sleep(1)
receipt = zend.reading("delivered", value=1, reference=order, data={"lid": "closed"})
print("Signed reading", receipt["reading"]["id"], receipt["reading_hash"][:16], "...")
zend.alert("Parcel for %s arrived" % order)
