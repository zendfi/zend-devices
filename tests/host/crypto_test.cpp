// Host test for ZendCrypto: the published vector, then key/message pairs from stdin
// ("key msg" per line) answered as "hmac sha" so tests/run_host_tests.sh can compare with Python.
#include <cstdio>
#include <cstring>
#include "ZendCrypto.h"
using namespace zend;
int main() {
  const char* raw = "{\"amount_kobo\":50000,\"reference\":\"wash|3\",\"request_id\":\"zl_abcdefghjk\"}";
  const char* line = "zdev1|11111111-2222-3333-4444-555555555555|42|payment.received|zl_abcdefghjk|50000|wash/3|1800000000|1d15dbd68e9edb6effa946062c2aedf3afe0f310c23cc1306b204fcd27652681";
  char h[65], m[65];
  sha256Hex(raw, strlen(raw), h);
  hmacSha256Hex("zdsig_test", 10, line, strlen(line), m);
  printf("sha %s\nhmac %s\n", h, m);
  static char key[300], msg[2000];
  while (scanf("%299s %1999s", key, msg) == 2) {
    hmacSha256Hex(key, strlen(key), msg, strlen(msg), m);
    sha256Hex(msg, strlen(msg), h);
    printf("%s %s\n", m, h);
  }
}
