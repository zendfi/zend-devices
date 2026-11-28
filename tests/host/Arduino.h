// Just enough of Arduino's Stream/Print to run ZendSerial on a PC.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>
#define F(s) (s)
class Stream {
 public:
  virtual ~Stream() {}
  virtual int available() = 0;
  virtual int read() = 0;
  virtual void write1(char c) = 0;
  void print(char c) { write1(c); }
  void print(const char* s) { while (s && *s) write1(*s++); }
  void print(long v) { print(std::to_string(v).c_str()); }
  void print(int v) { print((long)v); }
  void print(double v, int digits) { char b[40]; snprintf(b, sizeof b, "%.*f", digits, v); print(b); }
};
class FakeStream : public Stream {
 public:
  std::string in, out;
  size_t pos = 0;
  void feed(const char* s) { in += s; }
  int available() override { return (int)(in.size() - pos); }
  int read() override { return pos < in.size() ? (unsigned char)in[pos++] : -1; }
  void write1(char c) override { out += c; }
};
