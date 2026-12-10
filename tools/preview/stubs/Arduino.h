#pragma once
// Host stub of the Arduino core: only what the UI drawing stack touches.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <chrono>
#include <algorithm>
#include <cmath>
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define PROGMEM
#define IRAM_ATTR
#define pgm_read_byte(p) (*(p))
#define pgm_read_word(p) (*(p))
#include <cassert>
class String : public std::string {
 public:
  String() = default;
  String(const char* s) : std::string(s ? s : "") {}
  explicit String(const std::string& s) : std::string(s) {}
  String(int v) : std::string(std::to_string(v)) {}
  unsigned int length() const { return (unsigned int)size(); }
  bool isEmpty() const { return empty(); }
  size_t write(uint8_t c) { push_back((char)c); return 1; }
  size_t write(const uint8_t* b, size_t n) { append((const char*)b, n); return n; }
};
struct HostSerial {
  template <class... A> int printf(const char* f, A... a) { return std::fprintf(stderr, f, a...); }
  void println(const char* = "") {}
  void print(const char*) {}
  void begin(long) {}
  void flush() {}
  operator bool() const { return true; }
};
inline HostSerial Serial;
struct HostEsp {
  uint32_t getFreeHeap() const { return 200000; }
  uint32_t getMinFreeHeap() const { return 200000; }
  uint32_t getMaxAllocHeap() const { return 100000; }
  uint32_t getHeapSize() const { return 300000; }
  uint32_t getFreePsram() const { return 8000000; }
  void restart() {}
};
inline HostEsp ESP;
inline unsigned long millis() {
  using namespace std::chrono;
  return (unsigned long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
inline unsigned long micros() { return millis() * 1000UL; }
inline void delay(unsigned long) {}
inline void delayMicroseconds(unsigned) {}
inline void yield() {}
inline int digitalRead(int) { return 0; }
inline void digitalWrite(int, int) {}
inline void pinMode(int, int) {}
inline int analogRead(int) { return 0; }
using std::min;
using std::max;
