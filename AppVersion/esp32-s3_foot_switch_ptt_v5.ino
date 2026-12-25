/*
  Foot Switch PTT v5 -- single mode button + external RGB LED
  Board: ESP32-S3 Super Mini (ESP32-S3FH4R2)

  One momentary button cycles the mode:
    Hold F13 -> Tap Ctrl+Shift+M -> Tap Alt+A -> back to Hold F13
  Short press = next mode. Long press (1s) = jump straight back
  to Hold F13, so you can always get home without counting.
  Mode is saved to NVS flash on change and restored at boot;
  first run defaults to Hold F13.

  Wiring:
    Foot switch tip -> GPIO4, sleeve -> GND
    Mode button     -> GPIO5 and GND (normally-open momentary)
    External RGB LED (common cathode):
      Red leg   -> 330 ohm resistor -> GPIO6
      Green leg -> 330 ohm resistor -> GPIO7
      Blue leg  -> 330 ohm resistor -> GPIO8
      Common leg -> GND
    Common-anode LED instead? Common leg to 3V3 and set
    LED_COMMON_ANODE = true below. Resistors 220-1k all fine;
    330 is a good brightness/safety middle. Never wire an LED
    leg straight to a GPIO without a resistor.

  LED (external mirrors the onboard RGB):
    Idle dim mode color: blue F13 / purple Ctrl+Shift+M /
    amber Alt+A. Bright flash on change and at boot.
    Red while pedal down (hold) or believed unmuted (tap).
  Three separate LEDs work too, same pins: one LED + resistor
  per GPIO6/7/8, labeled F13 / Teams-Discord / Zoom. That is
  arguably clearer than remembering colors.

  Pin budget on this board: pedal 4, button 5, LED 6/7/8.
  Still free: 1, 2, 9, 10, 11, 12, 13. Avoid TX/RX if you
  want serial debugging, and 19/20 are USB.
  Tap modes: 2s pedal hold flips believed-mute LED only.
  Arduino IDE: ESP32S3 Dev Module, USB-OTG (TinyUSB),
  USB CDC On Boot Enabled, Flash 4MB, PSRAM QSPI.
*/

#include "USB.h"
#include "USBHIDKeyboard.h"
#include <Preferences.h>

#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE == 1
#error "Set Tools > USB Mode to 'USB-OTG (TinyUSB)' before uploading."
#endif

enum Mode : uint8_t { MODE_HOLD_F13, MODE_TAP_CTRL_SHIFT_M, MODE_TAP_ALT_A };

constexpr uint8_t FOOT_PIN = 4;
constexpr uint8_t BUTTON_PIN = 5;
constexpr uint8_t LED_PINS[3] = {6, 7, 8};  // R, G, B
constexpr bool LED_COMMON_ANODE = false;
constexpr uint32_t LONG_PRESS_MS = 1000;
constexpr uint8_t PTT_KEY = 0x68;  // F13 raw HID usage
constexpr uint32_t DEBOUNCE_MS = 25;
constexpr uint32_t RESYNC_HOLD_MS = 2000;
constexpr uint32_t MODE_FLASH_MS = 600;
constexpr bool SWITCH_ACTIVE_LOW = true;  // NO pedal: press = GPIO4 to GND

USBHIDKeyboard Keyboard;
Preferences prefs;
Mode currentMode = MODE_HOLD_F13;

bool stablePressed = false, lastReading = false;
uint32_t lastChangeMs = 0, pressedSinceMs = 0;
bool resyncDone = false, ignoreCurrentPress = false;
bool believedUnmuted[3] = {false, false, false};

bool buttonStable = false, buttonLast = false;
uint32_t buttonChangeMs = 0, buttonDownMs = 0;
bool longPressDone = false;

uint32_t modeFlashUntilMs = 0;
int16_t ledR = -1, ledG = -1, ledB = -1;

const char *modeName(Mode m) {
  switch (m) {
    case MODE_HOLD_F13: return "Hold F13";
    case MODE_TAP_CTRL_SHIFT_M: return "Tap Ctrl+Shift+M";
    case MODE_TAP_ALT_A: return "Tap Alt+A";
  }
  return "?";
}

bool readPedal() {
  bool p = (digitalRead(FOOT_PIN) == LOW);
  return SWITCH_ACTIVE_LOW ? p : !p;
}

void showLed(uint8_t r, uint8_t g, uint8_t b) {
  if (r == ledR && g == ledG && b == ledB) return;
  ledR = r; ledG = g; ledB = b;
  rgbLedWrite(RGB_BUILTIN, r, g, b);  // Onboard, GPIO48
  uint8_t vals[3] = {r, g, b};
  for (int i = 0; i < 3; i++) {
    int v = vals[i] * 4;  // Scale dim onboard values up for external LED
    if (v > 255) v = 255;
    analogWrite(LED_PINS[i], LED_COMMON_ANODE ? 255 - v : v);
  }
}

void refreshLed() {
  bool red = (currentMode == MODE_HOLD_F13)
                 ? (stablePressed && !ignoreCurrentPress)
                 : believedUnmuted[currentMode];
  if (red) { showLed(40, 0, 0); return; }
  bool bright = millis() < modeFlashUntilMs;
  switch (currentMode) {
    case MODE_HOLD_F13:
      showLed(0, 0, bright ? 60 : 8); break;
    case MODE_TAP_CTRL_SHIFT_M:
      showLed(bright ? 45 : 6, 0, bright ? 60 : 8); break;
    case MODE_TAP_ALT_A:
      showLed(bright ? 60 : 8, bright ? 27 : 4, 0); break;
  }
}

void applyMode(Mode mode) {
  bool changed = (mode != currentMode);
  currentMode = mode;
  Keyboard.releaseAll();
  if (stablePressed) ignoreCurrentPress = true;
  modeFlashUntilMs = millis() + MODE_FLASH_MS;
  if (changed) prefs.putUChar("mode", static_cast<uint8_t>(currentMode));
  Serial.print(changed ? "Mode: " : "Mode (unchanged): ");
  Serial.println(modeName(currentMode));
}

void updateButton() {
  bool reading = (digitalRead(BUTTON_PIN) == LOW);
  if (reading != buttonLast) {
    buttonLast = reading;
    buttonChangeMs = millis();
  }
  if (millis() - buttonChangeMs >= DEBOUNCE_MS &&
      buttonStable != buttonLast) {
    buttonStable = buttonLast;
    if (buttonStable) {
      buttonDownMs = millis();
      longPressDone = false;
    } else if (!longPressDone) {
      // Short press released: advance to next mode.
      applyMode(static_cast<Mode>((currentMode + 1) % 3));
    }
  }
  if (buttonStable && !longPressDone &&
      millis() - buttonDownMs >= LONG_PRESS_MS) {
    longPressDone = true;
    applyMode(MODE_HOLD_F13);  // Long press: straight home
  }
}

void sendMuteToggle() {
  if (currentMode == MODE_TAP_CTRL_SHIFT_M) {
    Keyboard.press(KEY_LEFT_CTRL);
    Keyboard.press(KEY_LEFT_SHIFT);
    Keyboard.press('m');
  } else {
    Keyboard.press(KEY_LEFT_ALT);
    Keyboard.press('a');
  }
  delay(30);
  Keyboard.releaseAll();
}

void onPedalDown() {
  pressedSinceMs = millis();
  resyncDone = false;
  if (currentMode == MODE_HOLD_F13) {
    Keyboard.pressRaw(PTT_KEY);
    Serial.println("PTT pressed (F13 down)");
  }
}

void onPedalUp() {
  if (ignoreCurrentPress) {
    ignoreCurrentPress = false;
    Serial.println("Press ignored (mode changed mid-press)");
    return;
  }
  if (currentMode == MODE_HOLD_F13) {
    Keyboard.releaseRaw(PTT_KEY);
    Serial.println("PTT released (F13 up)");
    return;
  }
  if (resyncDone) return;
  sendMuteToggle();
  believedUnmuted[currentMode] = !believedUnmuted[currentMode];
  Serial.println(believedUnmuted[currentMode]
                     ? "Mute toggled: now unmuted (assumed)"
                     : "Mute toggled: now muted (assumed)");
}

void setup() {
  pinMode(FOOT_PIN, INPUT_PULLUP);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  for (int i = 0; i < 3; i++) pinMode(LED_PINS[i], OUTPUT);
  Serial.begin(115200);

  prefs.begin("footptt", false);
  uint8_t saved = prefs.getUChar("mode", MODE_HOLD_F13);
  currentMode = (saved <= MODE_TAP_ALT_A) ? static_cast<Mode>(saved)
                                          : MODE_HOLD_F13;

  USB.manufacturerName("DIY");
  USB.productName("Foot Switch PTT");
  USB.serialNumber("FOOTPTT001");
  Keyboard.begin();
  USB.begin();
  Keyboard.releaseAll();
  modeFlashUntilMs = millis() + MODE_FLASH_MS;

  lastReading = readPedal();
  lastChangeMs = millis();
  stablePressed = lastReading;
  if (stablePressed) ignoreCurrentPress = true;

  Serial.print("Foot Switch PTT v5 ready. Mode: ");
  Serial.println(modeName(currentMode));
}

void loop() {
  updateButton();
  bool reading = readPedal();
  if (reading != lastReading) {
    lastReading = reading;
    lastChangeMs = millis();
  }
  if (millis() - lastChangeMs >= DEBOUNCE_MS && stablePressed != lastReading) {
    stablePressed = lastReading;
    if (stablePressed) onPedalDown(); else onPedalUp();
  }
  if (currentMode != MODE_HOLD_F13 && stablePressed &&
      !ignoreCurrentPress && !resyncDone &&
      millis() - pressedSinceMs >= RESYNC_HOLD_MS) {
    resyncDone = true;
    believedUnmuted[currentMode] = !believedUnmuted[currentMode];
    Serial.println("LED resynced (nothing sent)");
  }
  refreshLed();
  delay(1);
}
