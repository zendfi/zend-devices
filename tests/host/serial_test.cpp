// Host test for ZendSerial (the Uno side): feeds bridge lines in, checks callbacks, and checks the
// lines the board sends out.  Build: tests/run_host_tests.sh
#include <cstdio>
#include <cstring>
#include <string>
#include "Arduino.h"
#include "ZendSerial.h"

static std::string last;
static int fails = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); printf("%s %s\n", ok_ ? "PASS" : "FAIL", name); if (!ok_) fails++; } while (0)

void onPaid(const char* r, long k, const char* p, bool pass) { last = std::string("PAID ") + r + " " + std::to_string(k) + " " + p + (pass ? " 1" : " 0"); }
void onIn(const char* r, const char* p, bool pass, const char* n) { last = std::string("IN ") + r + " " + p + (pass ? " 1 " : " 0 ") + n; }
void onQr(const char* r, const char* u) { last = std::string("QR ") + r + " " + u; }
void onErr(const char* w, const char* m) { last = std::string("ERR ") + w + " " + m; }
void onCmd(const char* i, const char* n, const char* a) { last = std::string("CMD ") + i + " " + n + " " + a; }
void onCfg(const char* k, const char* v) { last += std::string("CFG ") + k + "=" + v + ";"; }
void onPass(const char* p, bool v) { last = std::string("PASS ") + p + (v ? " 1" : " 0"); }

int main() {
  FakeStream s;
  ZendSerial z;
  z.begin(s);
  z.onPaid(onPaid); z.onCheckin(onIn); z.onQr(onQr); z.onError(onErr); z.onCommand(onCmd); z.onConfig(onCfg); z.onPass(onPass);

  s.feed("PAID w123 50000 zp_abc 0\n"); z.loop();
  CHECK("paid", last == "PAID w123 50000 zp_abc 0");
  s.feed("IN door zp_abc 1 Tobi Ade\n"); z.loop();
  CHECK("check-in with name", last == "IN door zp_abc 1 Tobi Ade");
  s.feed("IN door zp_abc 0 \n"); z.loop();
  CHECK("check-in without name", last == "IN door zp_abc 0 ");
  s.feed("QR w1 https://app.usezend.app/a/zl_x\r\n"); z.loop();
  CHECK("qr with CRLF", last == "QR w1 https://app.usezend.app/a/zl_x");
  s.feed("ERR w1 That's more than this device can ask for\n"); z.loop();
  CHECK("error keeps spaces", last == "ERR w1 That's more than this device can ask for");
  s.feed("CMD c1 open {\"locker\":4}\n"); z.loop();
  CHECK("command args", last == "CMD c1 open {\"locker\":4}");
  s.feed("CMD c2 restart\n"); z.loop();
  CHECK("command without args", last == "CMD c2 restart {}");
  last = ""; s.feed("CFG price_ngn 600\nCFG minutes 25\n"); z.loop();
  CHECK("config lines", last == "CFG price_ngn=600;CFG minutes=25;");
  s.feed("PASS zp_abc 1\n"); z.loop();
  CHECK("pass", last == "PASS zp_abc 1");
  last = "untouched";
  std::string longLine = "PAID " + std::string(300, 'x') + " 1 zp 0\n";
  s.feed(longLine.c_str()); z.loop();
  CHECK("overlong line dropped", last == "untouched");
  s.feed("PAID w9 100 zp 0\n"); z.loop();
  CHECK("next line after overflow still works", last == "PAID w9 100 zp 0");
  s.feed("PAI"); z.loop(); s.feed("D w8 200 zp 1\n"); z.loop();
  CHECK("line split across reads", last == "PAID w8 200 zp 1");

  s.out.clear(); z.pay(500, "w 1", 0, "Wash,\n30 minutes");
  CHECK("pay line (spaces in ref, newline in note)", s.out == "PAY 500 w_1 0 Wash, 30 minutes\n");
  s.out.clear(); z.pay(1500, "daypass", 86400);
  CHECK("pay with pass", s.out == "PAY 1500 daypass 86400\n");
  s.out.clear(); z.checkin(nullptr);
  CHECK("checkin empty ref", s.out == "CHECKIN -\n");
  s.out.clear(); z.ack("c1", false, "Door jammed");
  CHECK("ack fail", s.out == "ACK c1 0 Door jammed\n");
  s.out.clear(); z.reading("weight", 42.5, "farmer-1", "kg");
  CHECK("reading", s.out == "READ weight 42.5000 farmer-1 kg\n");
  s.out.clear(); z.alert("Soap is low");
  CHECK("alert", s.out == "ALERT Soap is low\n");
  printf(fails ? "SOME FAILED\n" : "ALL OK\n");
  return fails ? 1 : 0;
}
