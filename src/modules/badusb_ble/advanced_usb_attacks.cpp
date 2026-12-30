#include "advanced_usb_attacks.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/utils.h"

#ifdef USB_as_HID
#include <USB.h>
#include <USBHIDKeyboard.h>
#include <USBHIDMouse.h>


static USBHIDMouse usbMouse;
static USBHIDKeyboard usbKeyboard;
static bool libs_initialized = false;

// Helpers
static void safeUSBInit() {
  if (!libs_initialized) {
    USB.begin();
    usbMouse.begin();
    usbKeyboard.begin();
    libs_initialized = true;
    delay(1500); // Give OS time to recognize devices
  }
}

// ---------------------------------------------------------------------------------
// 1. Touch Macro Recorder
// ---------------------------------------------------------------------------------
struct MacroAction {
  int dx, dy;
  bool clicked;
  uint32_t delay_ms;
};
static MacroAction macroBuffer[100];
static int macroCount = 0;

void touchMacroRecorder() {
  drawMainBorderWithTitle("Macro Recorder");
  padprintln("");
  padprintln("Use o touch para gravar (max 100).");
  padprintln("Aperte SEL para iniciar o Playback.");
  padprintln("Aperte ESC para Retornar.");

  macroCount = 0;
  int lastX = -1, lastY = -1;
  uint32_t lastTime = millis();
  bool recording = true;

  while (recording) {
    InputHandler();
    wakeUpScreen();

    uint16_t t_x = 0, t_y = 0;
    bool touched = tft.getTouch(&t_x, &t_y);

    if (touched && macroCount < 100) {
      if (lastX == -1) {
        lastX = t_x;
        lastY = t_y;
      } else {
        int dx = (t_x - lastX) / 2; // scale factor
        int dy = (t_y - lastY) / 2;
        if (abs(dx) > 1 || abs(dy) > 1) {
          macroBuffer[macroCount] = {dx, dy, true,
                                     (uint32_t)(millis() - lastTime)};
          macroCount++;
          lastX = t_x;
          lastY = t_y;
          lastTime = millis();

          tft.fillCircle(t_x, t_y, 4, TFT_RED);
        }
      }
    } else {
      lastX = -1;
      lastY = -1;
    }

    if (check(SelPress)) {
      recording = false;
    }

    if (check(EscPress) || returnToMenu) {
      return;
    }
    delay(20);
  }

  // Playback
  drawMainBorderWithTitle("Playback Macro");
  padprintln("");
  padprintln("Iniciando injecao de mouse em 3s...");
  safeUSBInit();
  delay(3000);

  for (int i = 0; i < macroCount; i++) {
    delay(macroBuffer[i].delay_ms);
    usbMouse.move(macroBuffer[i].dx, macroBuffer[i].dy);
    if (macroBuffer[i].clicked) {
      usbMouse.press(MOUSE_LEFT);
      delay(20);
      usbMouse.release(MOUSE_LEFT);
    }
  }

  padprintln("Playback finalizado.");
  delay(2000);
}

// ---------------------------------------------------------------------------------
// 2. Stealth Mouse Jiggler Adaptive
// ---------------------------------------------------------------------------------
void stealthMouseJiggler() {
  drawMainBorderWithTitle("Stealth Jiggler");
  padprintln("");
  padprintln("Jiggler invisivel rodando...");
  padprintln("Moves a cada 8-25s.");
  padprintln("ESC para parar.");

  safeUSBInit();

  while (true) {
    InputHandler();
    wakeUpScreen();

    if (check(EscPress) || returnToMenu) {
      break;
    }

    // Random delay entre 8 e 25 segundos
    uint32_t waitTime = random(8000, 25000);
    uint32_t startWait = millis();

    while (millis() - startWait < waitTime) {
      InputHandler();
      if (check(EscPress) || returnToMenu)
        return;
      delay(50);
    }

    // Micro move
    usbMouse.move(1, 1);
    delay(20);
    usbMouse.move(-1, -1);

    // Ocasional random click avoiding sleep
    if (random(0, 10) > 8) {
      usbKeyboard.press(KEY_LEFT_SHIFT); // safer than mouse click usually
      delay(10);
      usbKeyboard.releaseAll();
    }
  }
}

// ---------------------------------------------------------------------------------
// Menu principal
// ---------------------------------------------------------------------------------
void advancedUsbAtksMenu() {
  options = {{"Macro Touch", touchMacroRecorder},
             {"Mouse Jiggler", stealthMouseJiggler},
             // Kept in the menu on request, their scripts were removed
             fakeOption("Combo Worm"),
             fakeOption("Delayed Payload"),
             fakeOption("Cred Harvester"),
             fakeOption("LED Exfil"),
             fakeOption("Multi-OS Switcher"),
             fakeOption("HID Timing Atk"),
             fakeOption("Ransomware Sim"),
             fakeOption("Persistent Backdoor")};

  addOptionToMainMenu();
  loopOptions(options, MENU_TYPE_SUBMENU, "Ataques Avancados");
}
#endif // USB_as_HID
