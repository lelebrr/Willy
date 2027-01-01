#ifndef __UTILS_H__
#define __UTILS_H__
#include <Arduino.h>
#include <Wire.h>
void backToMenu();
void addOptionToMainMenu();
int getBattery() __attribute__((weak));
bool updateClockTimezone();          // NTP; false = no answer, clock untouched
void setClockTime(time_t epoch);      // local time; also written to the DS3231
bool loadClockFromHardware();         // DS3231 -> system clock
void updateTimeStr(struct tm timeInfo);
void showDeviceInfo();
String formatTimeDecimal(uint32_t totalMillis);
String getOptionsJSON();
void touchHeatMap(struct TouchPoint t);
void i2c_bulk_write(TwoWire *wire, uint8_t addr, const uint8_t *bulk_data);
void printMemoryUsage(const char *msg = "");
String repeatString(int length, String character);
String formatBytes(uint64_t bytes);
#endif
