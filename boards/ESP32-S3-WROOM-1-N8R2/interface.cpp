#include "../../include/interface.h"
#include <Arduino.h>
#include <nvs.h> // the Preferences library is not visible to variant files

// Externs for button states from globals.h, needed by InputHandler
extern volatile bool PrevPress;
extern volatile bool NextPress;
extern volatile bool UpPress;
extern volatile bool DownPress;
extern volatile bool SelPress;
extern volatile bool AnyKeyPress;
extern volatile bool EscPress;

// ===== Runtime device detection flags =====
// These are set once during _setup_gpio() and never change after.
static bool joystickDetected = false;
static bool joystickButtonDetected = false;

// Axis thresholds: below "low" is left/up, above "high" is right/down.
// Defaults for an uncalibrated KY-023; replaced by the calibrated center.
static int joyXLow = 1500, joyXHigh = 3500;
static int joyYLow = 1500, joyYHigh = 3500;

static bool applyJoystickCenter(int x, int y) {
  if (x < 500 || x > 3600 || y < 500 || y > 3600)
    return false; // not a centered stick
  joyXLow = x * 6 / 10;
  joyXHigh = x + (4095 - x) * 6 / 10;
  joyYLow = y * 6 / 10;
  joyYHigh = y + (4095 - y) * 6 / 10;
  return true;
}

// Called by the calibration screen; the center survives a reboot (NVS)
bool setJoystickCenter(int x, int y) {
  if (!applyJoystickCenter(x, y))
    return false;
  joystickDetected = true;
  nvs_handle_t nvs;
  if (nvs_open("joystick", NVS_READWRITE, &nvs) != ESP_OK)
    return false;
  bool saved = nvs_set_i32(nvs, "cx", x) == ESP_OK &&
               nvs_set_i32(nvs, "cy", y) == ESP_OK && nvs_commit(nvs) == ESP_OK;
  nvs_close(nvs);
  return saved;
}

/***************************************************************************************
** Function name: _setup_gpio()
** Location: main.cpp
** Description:   initial setup for the device
***************************************************************************************/
void _setup_gpio() {
  // Initial basic pin setup for S3 boards
#ifdef RGB_LED
  if (RGB_LED >= 0) {
    pinMode(RGB_LED, OUTPUT);
    digitalWrite(RGB_LED, LOW);
  }
#endif
#ifdef LED
  if (LED >= 0) {
    pinMode(LED, OUTPUT);
    digitalWrite(LED, LOW);
  }
#endif

  // Setup Joystick Button
#ifdef JOY_BTN_PIN
  if (JOY_BTN_PIN >= 0) {
    pinMode(JOY_BTN_PIN, INPUT_PULLUP);
  }
#endif

  // Detect joystick axes and button
  bool joyX = false, joyY = false, joyBtn = false;
#ifdef JOY_X_PIN
  if (JOY_X_PIN >= 0) {
    int avg = 0;
    for (int i = 0; i < 10; i++) {
      avg += analogRead(JOY_X_PIN);
      delay(1);
    }
    avg /= 10;
    if (avg > 100 && avg < 4000)
      joyX = true; // Valid range for joystick
  }
#endif
#ifdef JOY_Y_PIN
  if (JOY_Y_PIN >= 0) {
    int avg = 0;
    for (int i = 0; i < 10; i++) {
      avg += analogRead(JOY_Y_PIN);
      delay(1);
    }
    avg /= 10;
    if (avg > 100 && avg < 4000)
      joyY = true; // Valid range for joystick
  }
#endif
#ifdef JOY_BTN_PIN
  if (JOY_BTN_PIN >= 0) {
    // Button detection: read multiple times to check if it's stable high (not
    // connected would float)
    int highCount = 0;
    for (int i = 0; i < 10; i++) {
      if (digitalRead(JOY_BTN_PIN) == HIGH)
        highCount++;
      delay(1);
    }
    if (highCount >= 8)
      joyBtn = true; // Mostly high, likely connected with pullup
  }
#endif

  // Only enable joystick if BOTH axes are detected
  joystickDetected = joyX && joyY;
  joystickButtonDetected = joyBtn;
  nvs_handle_t nvs;
  if (nvs_open("joystick", NVS_READONLY, &nvs) == ESP_OK) {
    int32_t cx = 0, cy = 0;
    nvs_get_i32(nvs, "cx", &cx);
    nvs_get_i32(nvs, "cy", &cy);
    applyJoystickCenter(cx, cy);
    nvs_close(nvs);
  }
  if (!joystickDetected && (joyX || joyY)) {
    Serial.println("Warning: Joystick partially detected. Check connections.");
  }

  // CC1101 GDO Pins
#ifdef CC1101_GDO0
  if (CC1101_GDO0 >= 0)
    pinMode(CC1101_GDO0, INPUT);
#endif
#ifdef CC1101_GDO2
  if (CC1101_GDO2 >= 0)
    pinMode(CC1101_GDO2, INPUT);
#endif

  // NRF24 CE Pin
#ifdef NRF24_CE_PIN
  if (NRF24_CE_PIN >= 0)
    pinMode(NRF24_CE_PIN, OUTPUT);
#endif

  // startupApp is user-configurable, do not force here
}

/***************************************************************************************
** Function name: getBattery()
** location: display.cpp
** Description:   Delivers the battery value from 1-100
***************************************************************************************/
int getBattery() { return 0; } // S3 board has no battery monitoring by default

/***************************************************************************************
** Function name: isCharging()
** Description:   Default implementation that returns false
***************************************************************************************/
bool isCharging() { return false; }

/*********************************************************************
** Function: setBrightness
** location: settings.cpp
** set brightness value
**********************************************************************/
void _setBrightness(uint8_t brightval) {
#ifdef TFT_BL
  if (TFT_BL >= 0) {
    analogWrite(TFT_BL, (min<int>(brightval, 100) * 255 + 99) / 100); // brightval is a percentage
  }
#endif
}

/*********************************************************************
** Function: InputHandler
** Handles the variables PrevPress, NextPress, SelPress, AnyKeyPress and
* EscPress
**********************************************************************/
void InputHandler(void) {
  static uint32_t last_check = 0;
  if (millis() - last_check < 20)
    return;
  last_check = millis();

  // This board has no ESC key: a short press is OK (sent on release) and holding
  // the button is ESC (sent once, while still held).
  constexpr uint32_t ESC_HOLD_MS = 600;
  static bool btn_last_state = HIGH;
  static bool esc_sent = false;
  static uint32_t pressed_at = 0;

#ifdef JOY_BTN_PIN
  if (JOY_BTN_PIN >= 0) {
    bool btn_state = digitalRead(JOY_BTN_PIN);
    if (btn_state == LOW && btn_last_state == HIGH) {
      pressed_at = millis();
      esc_sent = false;
    } else if (btn_state == LOW && !esc_sent &&
               millis() - pressed_at >= ESC_HOLD_MS) {
      esc_sent = true;
      EscPress = true;
      AnyKeyPress = true;
    } else if (btn_state == HIGH && btn_last_state == LOW && !esc_sent) {
      SelPress = true;
      AnyKeyPress = true;
    }
    btn_last_state = btn_state;
  }
#endif

  // Floating pins would generate ghost presses
  if (!joystickDetected)
    return;

  // Joystick Navigation - KY-023 Funduino Shield Configuration
#ifdef JOY_X_PIN
  if (JOY_X_PIN >= 0) {
    int x = analogRead(JOY_X_PIN);
    // Also ESC: 1.5 s to the left is ESC, once each time it is held
    static uint32_t left_since = 0;
    static bool left_esc_sent = false;
    if (x >= joyXLow) {
      left_since = 0;
      left_esc_sent = false;
    } else if (!left_since) {
      left_since = millis() | 1;
    } else if (!left_esc_sent && millis() - left_since >= 1500) {
      left_esc_sent = true;
      EscPress = true;
    }

    if (x < joyXLow) {
      PrevPress = true;
      AnyKeyPress = true;
    } else if (x > joyXHigh) {
      NextPress = true;
      AnyKeyPress = true;
    }
  }
#endif

#ifdef JOY_Y_PIN
  if (JOY_Y_PIN >= 0) {
    int y = analogRead(JOY_Y_PIN);
    if (y < joyYLow) {
      UpPress = true;
      AnyKeyPress = true;
    } else if (y > joyYHigh) {
      DownPress = true;
      AnyKeyPress = true;
    }
  }
#endif
}

// ===== Getter functions for joystick detection =====
bool getJoystickDetected() { return joystickDetected; }

bool getJoystickButtonDetected() { return joystickButtonDetected; }
