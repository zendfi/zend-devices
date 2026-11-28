# Zend Devices

Build hardware on Zend with ESP32, Arduino and Raspberry Pi boards: take payments (and share them), sell passes, check people in, take settings and commands from the owner's phone, send alerts, and send readings Zend signs so a ZApp can settle a hold. The money goes to the Zend of the person (or ZApp) who owns the device; the board never holds money and can't send any.

Full guide: [docs.usezend.app/devices](https://docs.usezend.app/devices).

| Folder | For |
|---|---|
| `arduino/Zend` | Arduino library for ESP32, ESP8266, UNO R4 WiFi, MKR WiFi 1010, Nano 33 IoT and Nano RP2040 Connect, plus `ZendSerial` for boards with no network (Uno, Nano, Mega) through a bridge. Examples: `HelloZend`, `PayToWash`, `GymDoor`, `UnoPayToWash`, `SerialBridge` |
| `python` | `zend_device.py` for Raspberry Pi and other Linux boards (standard library only), and `zend_bridge.py` to bring an Uno online over USB. Examples: `water_dispenser.py`, `delivery_box.py` |
| `micropython` | `zend.py` for ESP32 and Raspberry Pi Pico W running MicroPython |
| `examples/zapp_settle_hold.mjs` | A ZApp server that pays a rider when a delivery box's signed reading says the parcel arrived |

## Quick start

1. Install the CLI (`npm i -g @zendfi/cli`) and pair: `zend device pair "Test box"`. Approve in the Zend app (Settings → Devices → Add).
2. Copy `deviceKey` (`zdevice_live_…`) and `signingSecret` from `~/.zend/devices/test-box.json` onto the board as `ZEND_DEVICE_KEY` / `ZEND_DEVICE_SECRET`.
3. Run an example, scan the QR with Zend, pay, and watch it switch on.

## Signature test vector

Every library checks `sig == hex(HMAC-SHA256(signing_secret, signed))` and that the last field of `signed` is `sha256(data_raw)`, then reads values from `data_raw`.

```
secret    zdsig_test
data_raw  {"amount_kobo":50000,"reference":"wash|3","request_id":"zl_abcdefghjk"}
signed    zdev1|11111111-2222-3333-4444-555555555555|42|payment.received|zl_abcdefghjk|50000|wash/3|1800000000|1d15dbd68e9edb6effa946062c2aedf3afe0f310c23cc1306b204fcd27652681
sig       6af6c67740040b970078f48ad104e0c3308ffb7c36bbe4cacf78aa32fdfcfa54
```

## Tests

- `tests/run_host_tests.sh`: runs on a laptop. Checks the Arduino SHA-256/HMAC against the test vector and 300 random cases, the Uno-side serial parser, the Pi bridge end to end (including a tampered event being dropped), and the Python and MicroPython signature checks.
- `tests/compile_all.sh`: compiles the examples for Uno, Nano, Mega, UNO R4 WiFi, MKR WiFi 1010, Nano 33 IoT, NodeMCU, Wemos D1 mini and Nano ESP32 with `arduino-cli`.

## Safety

- Assume a device key will be read out of a board one day. It can only ask people to pay the owner; remove lost devices in the Zend app.
- Turn on ESP32 flash encryption for devices in public places.
- Act only on events whose signature checks out and whose `reference` matches the request on screen.
- Store the event cursor so restarts don't miss or repeat payments.

MIT licence.
