#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#define PSTR(s) s
using std::min;
using std::max;
using voidFuncPtr = void (*)();
using PinMode = int;
constexpr int SERIAL_8N1 = 0, OUTPUT = 1, HIGH = 1, LOW = 0;
inline unsigned long timeOffset = 0;
inline unsigned long micros() { return timeOffset; }
inline unsigned long millis() { return micros()/1000; }
inline void delay(unsigned long ms) { timeOffset += ms * 1000; }
inline void delayMicroseconds(unsigned long us) { timeOffset += us; }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}

struct Print {
    std::string tx;
    size_t write(uint8_t c) { tx += char(c); return 1; }
    size_t write(const char *s, size_t n) { tx.append(s,n); return n; }
    size_t write(const uint8_t *s, size_t n) { return write(reinterpret_cast<const char*>(s),n); }
    size_t write(const char *s) { return write(s,strlen(s)); }
    void print(char c) { write(c); }
    void print(const char *s) { write(s); }
    void print(char *s) { write(s); }
    template<class T> void print(T n) { tx += std::to_string(n); }
    template<class T> void print(T n, int base) { if (base != 10) std::abort(); print(n); }
    void println() { write("\r\n"); }
    template<class T> void println(T value) { print(value); println(); }
};

struct Stream : Print {
    std::string rx;
    int available() const { return rx.size(); }
    int read() {
        if (rx.empty()) return -1;
        unsigned char c = rx.front();
        rx.erase(0,1);
        return c;
    }
};
struct HardwareSerial : Stream {
    void begin(unsigned long, int) {}
    void end() {}
};
constexpr int INPUT = 0, CHANGE = 2;
inline int analogRead(int) { return 0; }
inline int digitalRead(int) { return 0; }
inline int digitalPinToInterrupt(int pin) { return pin; }
inline void attachInterrupt(int, voidFuncPtr, int) {}
inline HardwareSerial Serial;
