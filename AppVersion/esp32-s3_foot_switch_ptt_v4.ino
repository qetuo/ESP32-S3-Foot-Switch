/*
  Foot Switch PTT v4 for Windows -- three momentary mode buttons
  Board: ESP32-S3 Super Mini (ESP32-S3FH4R2, e.g. QIQIAZI Amazon listing)

  v3 used an SP3T selector. v4 uses three momentary pushbuttons,
  one per mode: press a button and that mode latches in software.
  The mode is saved to NVS flash on every change, so it survives
  power loss. First run / erased flash defaults to Hold F13.
  NVS wear is a non-issue: one write per mode change, wear-leveled.

  Wiring:
    Foot switch tip    -> pad "4" (GPIO4);  sleeve -> GND
    Button 1 Hold F13         -> pad "5" (GPIO5) and GND
    Button 2 Tap Ctrl+Shift+M -> pad "6" (GPIO6) and GND
    Button 3 Tap Alt+A        -> pad "7" (GPIO7) and GND
    Plain normally-open momentary switches, no resistors
    (internal pull-ups). Shared GND rail serves all buttons.
    4-pin tact switch note: opposite pins are joined internally;
    wire GPIO to one side, GND to the other. If a button is
    always-on or never-on, rotate it 90 degrees.

  LED: idle dim mode color (blue F13 / purple Ctrl+Shift+M /
  amber Alt+A), bright flash on press and at boot, red while
  pedal down (hold) or believed unmuted (tap). Pressing the
  current mode's button just re-flashes: a "what mode?" check.
  Two buttons at once = fumble, ignored until both released.
  Mode change mid-pedal-press releases all keys and swallows
  that press. Tap modes: 2s pedal hold flips LED only, for
  resyncing with the app's real mute state. Believed mute is
  RAM-only and resets to "muted" on power loss.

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
constexpr uint8_t BUTTON_PINS[3] = {5, 6, 7};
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

bool buttonStable[3] = {false, false, false};
bool buttonLast[3] = {false, false, false};
uint32_t buttonChangeMs[3] = {0, 0, 0};
bool buttonsFumbled = false;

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
  rgbLedWrite(RGB_BUILTIN, r, g, b);  // GPIO48 on S3 Super Mini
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

void updateButtons() {
  bool newlyDown[3] = {false, false, false};
  int downCount = 0;
  for (int i = 0; i < 3; i++) {
    bool reading = (digitalRead(BUTTON_PINS[i]) == LOW);
    if (reading != buttonLast[i]) {
      buttonLast[i] = reading;
      buttonChangeMs[i] = millis();
    }
    if (millis() - buttonChangeMs[i] >= DEBOUNCE_MS &&
        buttonStable[i] != buttonLast[i]) {
      buttonStable[i] = buttonLast[i];
      if (buttonStable[i]) newlyDown[i] = true;
    }
    if (buttonStable[i]) downCount++;
  }
  if (downCount == 0) buttonsFumbled = false;
  if (buttonsFumbled) return;
  int pressed = -1;
  for (int i = 0; i < 3; i++) {
    if (newlyDown[i]) {
      if (pressed >= 0) { buttonsFumbled = true; return; }
      pressed = i;
    }
  }
  if (pressed >= 0 && downCount > 1) { buttonsFumbled = true; return; }
  if (pressed >= 0) applyMode(static_cast<Mode>(pressed));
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
  for (int i = 0; i < 3; i++) pinMode(BUTTON_PINS[i], INPUT_PULLUP);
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

  Serial.print("Foot Switch PTT v4 ready. Mode: ");
  Serial.println(modeName(currentMode));
}

void loop() {
  updateButtons();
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
