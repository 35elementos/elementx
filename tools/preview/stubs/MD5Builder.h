#pragma once
#include <Arduino.h>
struct MD5Builder {
  void begin() {}
  void add(const String&) {}
  void calculate() {}
  String toString() { return String("d41d8cd98f00b204e9800998ecf8427e"); }
};
