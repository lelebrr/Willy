#include "utils.h"
#include "core/wifi/wifi_common.h" //to return MAC addr
#include "scrollableTextArea.h"
#include <WiFiUdp.h>
#include <Wire.h>
#include <globals.h>

/*********************************************************************
**  Function: backToMenu
**  sets the global var to be be used in the options second parameter
**  and returnToMenu will be user do handle the breaks of all loops

when using loopfunctions with an option to "Back to Menu", use:

add this option:
    options.push_back({"Menu Principal", [=]() { backToMenu(); }});

while(1) {
    if(returnToMenu) break; // stop this loop and return to the previous loop

    ...
    loopOptions(options);
    ...
}
*/

void backToMenu() { returnToMenu = true; }

void addOptionToMainMenu() {
    returnToMenu = false;
    options.push_back({"Menu Principal", backToMenu});
}

/***************************************************************************************
** Function name: getBattery()
** Description:   Returns the battery value from 1-100
***************************************************************************************/
int getBattery() {
    return 0;
}

#if !defined(HAS_RTC) && GROVE_SDA >= 0
// DS3231 (I2C 0x68) keeps the local time while the board is off
#define DS3231_ADDR 0x68
static uint8_t bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
static uint8_t unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

static bool ds3231Read(uint8_t reg, uint8_t *buf, uint8_t len) {
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission() != 0) return false;
    if (Wire.requestFrom(DS3231_ADDR, (int)len) != len) return false;
    for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
    return true;
}

static bool loadHardwareClock(time_t &epoch) {
    Wire.begin(GROVE_SDA, GROVE_SCL);
    uint8_t status, r[7];
    if (!ds3231Read(0x0F, &status, 1) || (status & 0x80)) return false; // oscillator stopped: time lost
    if (!ds3231Read(0x00, r, 7) || (r[2] & 0x40)) return false;         // 12h mode is never written here
    struct tm t = {};
    t.tm_sec = unbcd(r[0] & 0x7F);
    t.tm_min = unbcd(r[1] & 0x7F);
    t.tm_hour = unbcd(r[2] & 0x3F);
    t.tm_mday = unbcd(r[4] & 0x3F);
    t.tm_mon = unbcd(r[5] & 0x1F) - 1;
    t.tm_year = unbcd(r[6]) + 100;
    if (t.tm_sec > 59 || t.tm_min > 59 || t.tm_hour > 23 || t.tm_mday < 1 || t.tm_mday > 31 || t.tm_mon < 0 ||
        t.tm_mon > 11)
        return false;
    epoch = mktime(&t);
    return true;
}

static void saveHardwareClock(time_t epoch) {
    Wire.begin(GROVE_SDA, GROVE_SCL);
    struct tm t;
    localtime_r(&epoch, &t);
    uint8_t status;
    if (!ds3231Read(0x0F, &status, 1)) return; // no DS3231 on the bus
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(0x00);
    Wire.write(bcd(t.tm_sec));
    Wire.write(bcd(t.tm_min));
    Wire.write(bcd(t.tm_hour));
    Wire.write(t.tm_wday + 1);
    Wire.write(bcd(t.tm_mday));
    Wire.write(bcd(t.tm_mon + 1));
    Wire.write(bcd(t.tm_year % 100));
    if (Wire.endTransmission() != 0) return;
    Wire.beginTransmission(DS3231_ADDR); // clear "time lost"
    Wire.write(0x0F);
    Wire.write(status & 0x7F);
    Wire.endTransmission();
}
#else
static bool loadHardwareClock(time_t &) { return false; }
static void saveHardwareClock(time_t) {}
#endif

static void applyClock(time_t epoch) {
    struct timeval tv = {.tv_sec = epoch};
    settimeofday(&tv, nullptr);
    clock_set = true;
}

void setClockTime(time_t epoch) {
    applyClock(epoch);
    saveHardwareClock(epoch);
}

bool loadClockFromHardware() {
    time_t epoch;
    if (!loadHardwareClock(epoch)) return false;
    applyClock(epoch);
    return true;
}

bool updateClockTimezone() {
    if (!wifiConnected) return false;
    if (!timeClient) timeClient = new NTPClient(*new WiFiUDP(), "pool.ntp.org", 0, 0);
    timeClient->begin();
    if (!timeClient->forceUpdate() && !timeClient->forceUpdate()) return false;

    timeClient->setTimeOffset(willyConfig.tmz * 3600);

    localTime = timeClient->getEpochTime() + (willyConfig.dst ? 3600 : 0);

#if defined(HAS_RTC)
    struct tm *timeinfo = localtime(&localTime);
    RTC_TimeTypeDef TimeStruct;
    TimeStruct.Hours = timeinfo->tm_hour;
    TimeStruct.Minutes = timeinfo->tm_min;
    TimeStruct.Seconds = timeinfo->tm_sec;
    _rtc.SetTime(&TimeStruct);
    updateTimeStr(_rtc.getTimeStruct());
    struct timeval tv = {.tv_sec = localTime};
    settimeofday(&tv, nullptr);
#else
    setClockTime(localTime);
    updateTimeStr(rtc.getTimeStruct());
#endif
    return true;
}

void updateTimeStr(struct tm timeInfo) {
    if (willyConfig.clock24hr) {
        // Use 24 hour format
        snprintf(
            timeStr, sizeof(timeStr), "%02d:%02d:%02d", timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec
        );
    } else {
        // Use 12 hour format with AM/PM
        int hour12 = (timeInfo.tm_hour == 0)   ? 12
                     : (timeInfo.tm_hour > 12) ? timeInfo.tm_hour - 12
                                               : timeInfo.tm_hour;
        const char *ampm = (timeInfo.tm_hour < 12) ? "AM" : "PM";

        snprintf(
            timeStr, sizeof(timeStr), "%02d:%02d:%02d %s", (uint8_t)hour12, (uint8_t)timeInfo.tm_min, (uint8_t)timeInfo.tm_sec, ampm
        );
    }
}

void showDeviceInfo() {
    ScrollableTextArea area = ScrollableTextArea("DEVICE INFO");

    area.addLine("Willy Version: " + String(WILLY_VERSION));
    area.addLine("EEPROM size: " + String(EEPROMSIZE));
    area.addLine("");
    area.addLine("[MEMORY]");
    area.addLine("Total heap: " + formatBytes(ESP.getHeapSize()));
    area.addLine("Free heap: " + formatBytes(ESP.getFreeHeap()));
    if (psramFound()) {
        area.addLine("Total PSRAM: " + formatBytes(ESP.getPsramSize()));
        area.addLine("Free PSRAM: " + formatBytes(ESP.getFreePsram()));
    }
    area.addLine("");
    area.addLine("[NETWORK]");
    area.addLine("MAC addr: " + String(WiFi.macAddress()));
    String localIP = WiFi.localIP().toString();
    String softAPIP = WiFi.softAPIP().toString();
    String ipStatus = (WiFi.status() == WL_CONNECTED) ? (localIP != "0.0.0.0"    ? localIP
                                                         : softAPIP != "0.0.0.0" ? softAPIP
                                                                                 : "No valid IP")
                                                      : "Not connected";
    area.addLine("IP address: " + ipStatus);
    area.addLine("");
    area.addLine("[STORAGE]");
    area.addLine("LittleFS total: " + formatBytes(LittleFS.totalBytes()));
    area.addLine("LittleFS used: " + formatBytes(LittleFS.usedBytes()));
    area.addLine("LittleFS free: " + formatBytes(LittleFS.totalBytes() - LittleFS.usedBytes()));
    area.addLine("");
    area.addLine("SD Card total: " + formatBytes(SD.totalBytes()));
    area.addLine("SD Card used: " + formatBytes(SD.usedBytes()));
    area.addLine("SD Card free: " + formatBytes(SD.totalBytes() - SD.usedBytes()));
    area.addLine("");

#ifdef HAS_SCREEN
    area.addLine("[SCREEN]");
    area.addLine("Rotation: " + String(ROTATION));
    area.addLine("Width: " + String(tftWidth) + "px");
    area.addLine("Height: " + String(tftHeight) + "px");
    area.addLine("Brightness: " + String(willyConfig.bright) + "%");
    area.addLine("");
#endif

    area.addLine("[GPIO]");
    area.addLine("GROVE_SDA: " + String(willyConfigPins.i2c_bus.sda));
    area.addLine("GROVE_SCL: " + String(willyConfigPins.i2c_bus.scl));
    area.addLine("SERIAL TX: " + String(willyConfigPins.uart_bus.tx));
    area.addLine("SERIAL RX: " + String(willyConfigPins.uart_bus.rx));
    area.addLine("SPI_SCK_PIN: " + String(SPI_SCK_PIN));
    area.addLine("SPI_MOSI_PIN: " + String(SPI_MOSI_PIN));
    area.addLine("SPI_MISO_PIN: " + String(SPI_MISO_PIN));
    area.addLine("SPI_SS_PIN: " + String(SPI_SS_PIN));
    area.addLine("IR TX: " + String(TXLED));
    area.addLine("IR RX: " + String(RXLED));
    area.addLine("");

// Battery info removed

    area.show();
}

#if defined(HAS_TOUCH)
/*********************************************************************
** Function: touchHeatMap
** Touchscreen Mapping, include this function after reading the touchPoint
**********************************************************************/
void touchHeatMap(struct TouchPoint t) {
    int third_x = tftWidth / 3;
    int third_y = tftHeight / 3;

    if (t.x > third_x * 0 && t.x < third_x * 1 && t.y > third_y) PrevPress = true;
    if (t.x > third_x * 1 && t.x < third_x * 2 && ((t.y > third_y && t.y < third_y * 2) || t.y > tftHeight))
        SelPress = true;
    if (t.x > third_x * 2 && t.x < third_x * 3) NextPress = true;
    if (t.x > third_x * 0 && t.x < third_x * 1 && t.y < third_y) EscPress = true;
    if (t.x > third_x * 1 && t.x < third_x * 2 && t.y < third_y) UpPress = true;
    if (t.x > third_x * 1 && t.x < third_x * 2 && t.y > third_y * 2 && t.y < third_y * 3) DownPress = true;
    /*
                        Touch area Map
                ________________________________ 0
                |   Esc   |   UP    |         |
                |_________|_________|         |_> third_y
                |         |   Sel   |         |
                |         |_________|  Next   |_> third_y*2
                |  Prev   |  Down   |         |
                |_________|_________|_________|_> third_y*3
                |__Prev___|___Sel___|__Next___| 20 pixel touch area where the touchFooter is drawn
                0         L third_x |         |
                                    Lthird_x*2|
                                              Lthird_x*3
    */
}

#endif

String getOptionsJSON() {
    String menutype = "regular_menu";
    if (menuOptionType == 0) menutype = "main_menu";
    else if (menuOptionType == 1) menutype = "sub_menu";

    String response = "{\"width\":" + String(tftWidth) + ", \"height\":" + String(tftHeight) +
                      ",\"menu\":\"" + menutype + "\",\"menu_title\":\"" + menuOptionLabel +
                      "\", \"options\":[";
    int i = 0;
    int sel = 0;
    for (auto opt : options) {
        response += "{\"n\":" + String(i) + ",\"label\":\"" + opt.label + "\"}";
        if (opt.hovered) sel = i;
        i++;
        if ((size_t)i < options.size()) response += ",";
    }
    response += "], \"active\":" + String(sel) + "}";
    return response;
}

/*********************************************************************
** Function: i2c_bulk_write
** Sends múltiple registers via I2C using a compact table.
   bulk_data example..
   const uint8_t bulk_data[] = {
      2, 0x00, 0x00,       // <- datalen = 2, reg = 0x00, data = 0x00
      3, 0x01, 0x00, 0x02, // <- datalen = 3, reg = 0x01, data = 0x00, 0x02
      0 };                 // <- datalen 0 is end of data.
**********************************************************************/
void i2c_bulk_write(TwoWire *wire, uint8_t addr, const uint8_t *bulk_data) {
    const uint8_t *p = bulk_data;
    while (true) {
        uint8_t datalen = *p++;
        if (datalen == 0) { break; } // --- end of table ---
        uint8_t reg = *p++;
        wire->beginTransmission(addr);
        wire->write(reg);
        for (uint8_t i = 0; i < (uint8_t)(datalen - 1); i++) { wire->write(*p++); }
        uint8_t error = wire->endTransmission();
        if (error != 0) { log_e("I2C Write error %d", error); }
        delay(1);
    }
}

String formatTimeDecimal(uint32_t totalMillis) {
    uint16_t minutes = totalMillis / 60000;
    float seconds = (totalMillis % 60000) / 1000.0;

    char buffer[32];
    sprintf(buffer, "%02d:%06.3f", minutes, seconds);
    return String(buffer);
}

void printMemoryUsage(const char *msg) {
    Serial.printf(
        "%s:\nPSRAM: [Free: %lu, max alloc: %lu],\nRAM: [Free: %lu, "
        "max alloc: %lu]\n\n",
        msg,
        ESP.getFreePsram(),
        ESP.getMaxAllocPsram(),
        ESP.getFreeHeap(),
        ESP.getMaxAllocHeap()
    );
}

String repeatString(int length, String character) {
    String result = "";
    for (int i = 0; i < length; i++) { result += character; }
    return result;
}

String formatBytes(uint64_t bytes) {
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    int unitIndex = 0;
    float size = bytes;

    while (size >= 1024.0 && unitIndex < 4) {
        size /= 1024.0;
        unitIndex++;
    }

    if (unitIndex == 0) {
        return String(bytes) + " " + units[unitIndex];
    } else {
        return String(size, 2) + " " + units[unitIndex];
    }
}
