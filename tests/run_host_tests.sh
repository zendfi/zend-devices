#!/bin/bash
# Tests that run on a laptop, no boards needed: the portable crypto (against the published vector
# and 300 random cases checked with Python), the Uno-side serial parser, the Pi bridge end to end,
# and the Python and MicroPython signature checks.
set -e
T="$(cd "$(dirname "$0")" && pwd)"
SRC="$T/../arduino/Zend/src"
OUT=$(mktemp -d)

echo "== crypto"
g++ -std=c++17 -O2 -Wall -I "$SRC" "$T/host/crypto_test.cpp" "$SRC/ZendCrypto.cpp" -o "$OUT/crypto"
python3 - "$OUT/crypto" <<'EOF'
import hmac, hashlib, random, string, subprocess, sys
cases = []
for _ in range(300):
    k = ''.join(random.choices(string.ascii_letters + string.digits, k=random.choice([1, 10, 63, 64, 65, 100, 200])))
    m = ''.join(random.choices(string.ascii_letters + string.digits + '|_-', k=random.randint(1, 1500)))
    cases.append((k, m))
out = subprocess.run([sys.argv[1]], input='\n'.join(f'{k} {m}' for k, m in cases), capture_output=True, text=True).stdout.split('\n')
assert out[0] == 'sha 1d15dbd68e9edb6effa946062c2aedf3afe0f310c23cc1306b204fcd27652681', out[0]
assert out[1] == 'hmac 6af6c67740040b970078f48ad104e0c3308ffb7c36bbe4cacf78aa32fdfcfa54', out[1]
bad = sum(line != f"{hmac.new(k.encode(), m.encode(), hashlib.sha256).hexdigest()} {hashlib.sha256(m.encode()).hexdigest()}"
          for (k, m), line in zip(cases, out[2:]))
print("PASS published vector")
print(("PASS" if bad == 0 else "FAIL") + f" 300 random cases ({bad} mismatched)")
sys.exit(1 if bad else 0)
EOF

echo "== serial parser (Uno side)"
g++ -std=c++17 -Wall -I "$T/host" -I "$SRC" "$T/host/serial_test.cpp" "$SRC/ZendSerial.cpp" -o "$OUT/serial"
"$OUT/serial"

echo "== Pi bridge end to end"
python3 -u "$T/bridge_test.py"

echo "== Python and MicroPython signature checks"
python3 - "$T/.." <<'EOF'
import sys; sys.path[:0] = [sys.argv[1] + '/python', sys.argv[1] + '/micropython']
import zend_device, zend
raw = '{"amount_kobo":50000,"reference":"wash|3","request_id":"zl_abcdefghjk"}'
line = 'zdev1|11111111-2222-3333-4444-555555555555|42|payment.received|zl_abcdefghjk|50000|wash/3|1800000000|1d15dbd68e9edb6effa946062c2aedf3afe0f310c23cc1306b204fcd27652681'
sig = '6af6c67740040b970078f48ad104e0c3308ffb7c36bbe4cacf78aa32fdfcfa54'
ok = zend_device.verify('zdsig_test', line, sig, raw) and not zend_device.verify('zdsig_test', line, sig, raw + ' ') \
     and zend.verify('zdsig_test', line, sig, raw) and not zend.verify('zdsig_test', line, sig, raw + ' ')
print(("PASS" if ok else "FAIL") + " vector accepted, tampered data refused (both)")
sys.exit(0 if ok else 1)
EOF
rm -rf "$OUT"
echo "ALL HOST TESTS PASSED"
