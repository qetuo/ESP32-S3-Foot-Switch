/*
  Foot Switch PTT v5.1 -- single mode button + 3 labeled LEDs
  Board: ESP32-S3 Super Mini (ESP32-S3FH4R2)

  Same as v5 (one button cycles modes, long press = Hold F13,
  mode saved to NVS and restored at boot), but state is shown
  on three separate LEDs you label, instead of one RGB LED:
    LED 1 "F13"            -> 330 ohm resistor -> GPIO6
    LED 2 "Teams/Discord"  -> 330 ohm resistor -> GPIO7
    LED 3 "Zoom"           -> 330 ohm resistor -> GPIO8
    All LED cathodes (short leg / flat side) -> GND.
  Any LED colors; blue / green / amber reads well, or match
  the onboard colors. Resistors 220-1k, 330 is a good middle.
  Never wire an LED straight to a GPIO without a resistor.

  Wiring:
    Foot switch tip -> GPIO4, sleeve -> GND
    Mode button     -> GPIO5 and GND (normally-open momentary)

  LED behavior:
    Current mode's LED glows dim at idle, flashes bright on
    a mode change and at boot, and goes full bright while the
    pedal is down (hold mode) or you are believed unmuted
    (tap modes). The onboard RGB mirrors the mode color.
  Short press cycles F13 -> Ctrl+Shift+M -> Alt+A; 1s long
  press jumps back to Hold F13. Tap modes: 2s pedal hold
  flips believed-mute indication only.
  Pins still free: 1, 2, 9, 10, 11, 12, 13.
  Arduino IDE: ESP32S3 Dev Module, USB-OTG (TinyUSB),
  USB CDC On Boot Enabled, Flash 4MB, PSRAM QSPI.

  NEW in v5.2 (from v5.1): transmit time-out timer (TOT) + buzzer.
    F13 hold mode only -- tap mute modes are never timed.
    Default: warning beeps start 15s before a 120s limit; at the
    limit F13 is released for you and the pedal must be released
    before it will key again. Set TOT_SECONDS = 0 to disable.
    Buzzer on GPIO9. A tiny 2-pin motherboard speaker is
    usually a PASSIVE magnetic speaker (often 8-16 ohm): do NOT
    wire it straight to a GPIO, that draws far too much current.
    Drive it through an NPN transistor (2N2222/BC337): GPIO9
    -> 1k resistor -> base, emitter -> GND, speaker between
    5V (or 3V3) and collector, plus a flyback diode (1N4148)
    across the speaker, stripe toward 5V. A piezo buzzer is
    high-impedance and can run GPIO9 -> 100 ohm -> piezo -> GND.
    BUZZER_ACTIVE = false suits passive speaker/piezo (tone);
    set true only for an active buzzer with built-in oscillator.
    No buzzer wired? Set BUZZER_ENABLED = false; TOT still works
    and the LED blinks during warning/lockout.

  RELEASE: Full edition (from v5.2_tot). All features: three
    modes (Hold F13 / Tap Ctrl+Shift+M / Tap Alt+A), one mode
    button (short press cycles, long press = F13), mode saved
    to flash, TOT + buzzer on F13 mode, boot-held pedal ignored.
    External LEDs on GPIO6/7/8 are ONE wiring choice, not a
    separate sketch: three labeled LEDs (default) OR one RGB
    LED on the same pins -- set LED_STYLE_RGB = true for RGB.
    SP3T selector and three-button variants retired: a momentary
    button is cheaper and simpler. See wiring diagrams.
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
constexpr uint8_t LED_PINS[3] = {6, 7, 8};  // Labeled LEDs F13/CSM/Alt+A,
                                            // or RGB LED R/G/B legs
constexpr bool LED_STYLE_RGB = false;  // false = 3 labeled LEDs (default)
                                       // true  = 1 common-cathode RGB LED
constexpr bool LED_COMMON_ANODE = false;  // RGB only: common leg to 3V3
constexpr uint32_t LONG_PRESS_MS = 1000;
constexpr uint8_t PTT_KEY = 0x68;  // F13 raw HID usage
constexpr uint32_t DEBOUNCE_MS = 25;
constexpr uint32_t RESYNC_HOLD_MS = 2000;
constexpr uint32_t MODE_FLASH_MS = 600;
constexpr bool SWITCH_ACTIVE_LOW = true;  // NO pedal: press = GPIO4 to GND

// ---------- Transmit time-out timer (TOT), F13 mode only ----------
constexpr uint8_t BUZZER_PIN = 9;
constexpr uint32_t TOT_SECONDS = 120;       // 0 = TOT disabled
constexpr uint32_t TOT_WARN_SECONDS = 15;   // Warn this long before cutoff
constexpr bool BUZZER_ENABLED = true;
constexpr bool BUZZER_ACTIVE = false;  // false = passive speaker/piezo (tone)
constexpr uint16_t BUZZER_FREQ_HZ = 2000;
// ------------------------------------------------------------------
int totLedBlink();  // Forward declaration (defined with TOT code below)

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
}

void writeExternal(int r, int g, int b) {
  int vals[3] = {r, g, b};
  for (int i = 0; i < 3; i++) {
    int v = vals[i];
    if (LED_STYLE_RGB && LED_COMMON_ANODE) v = 255 - v;
    analogWrite(LED_PINS[i], v);
  }
}
void showModeLeds(int level) {
  if (!LED_STYLE_RGB) {
    // Only the current mode's labeled LED lights, at `level` (0-255).
    for (int i = 0; i < 3; i++) {
      analogWrite(LED_PINS[i], i == currentMode ? level : 0);
    }
    return;
  }
  // RGB LED: mode color at `level` (blue / purple / amber).
  switch (currentMode) {
    case MODE_HOLD_F13:        writeExternal(0, 0, level); break;
    case MODE_TAP_CTRL_SHIFT_M: writeExternal(level, 0, level); break;
    case MODE_TAP_ALT_A:       writeExternal(level, level / 2, 0); break;
  }
}
void showExternalActive(int level) {
  // Pedal down / believed unmuted / TOT warning.
  if (LED_STYLE_RGB) writeExternal(level, 0, 0);  // red
  else showModeLeds(level);                       // labeled LED full bright
}

void refreshLed() {
  bool active = (currentMode == MODE_HOLD_F13)
                 ? (stablePressed && !ignoreCurrentPress)
                 : believedUnmuted[currentMode];
  bool bright = millis() < modeFlashUntilMs;
  { int b = totLedBlink();
    if (b >= 0) { if (b) showExternalActive(255); else writeExternal(0,0,0); if (b) showLed(40,0,0); else showLed(0,0,0); return; } }
  if (active) showExternalActive(255); else showModeLeds(bright ? 255 : 30);
  if (active) { showLed(40, 0, 0); return; }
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


// ---------- TOT implementation ----------
bool totActive = false;
bool totLockedOut = false;
uint32_t totStartMs = 0;
uint32_t totNextBeepMs = 0;
uint32_t buzzerUntilMs = 0;

void buzzerOff() {
  if (!BUZZER_ACTIVE) noTone(BUZZER_PIN);
  digitalWrite(BUZZER_PIN, LOW);
  buzzerUntilMs = 0;
}
void buzzerBeep(uint32_t ms) {
  if (!BUZZER_ENABLED) return;
  if (BUZZER_ACTIVE) digitalWrite(BUZZER_PIN, HIGH);
  else tone(BUZZER_PIN, BUZZER_FREQ_HZ);
  buzzerUntilMs = millis() + ms;
}
// -1 = LED normal, 0 = blink off phase, 1 = blink red phase.
int totLedBlink() {
  if (TOT_SECONDS == 0) return -1;
  if (totLockedOut) return (millis() / 250) % 2 ? 1 : 0;
  if (totActive) {
    uint32_t elapsed = (millis() - totStartMs) / 1000;
    if (elapsed + TOT_WARN_SECONDS >= TOT_SECONDS)
      return (millis() / 250) % 2 ? 1 : 0;
  }
  return -1;
}
void updateTOT(bool f13ModeActive) {
  if (buzzerUntilMs && millis() >= buzzerUntilMs) buzzerOff();
  if (!stablePressed) {
    totActive = false;
    totLockedOut = false;
    totNextBeepMs = 0;
    return;
  }
  if (!f13ModeActive || TOT_SECONDS == 0 || totLockedOut) {
    totActive = false;
    return;
  }
  if (!totActive) {
    totActive = true;
    totStartMs = millis();
    totNextBeepMs = 0;
  }
  uint32_t elapsedMs = millis() - totStartMs;
  uint32_t limitMs = TOT_SECONDS * 1000UL;
  if (elapsedMs >= limitMs) {
    Keyboard.releaseRaw(PTT_KEY);  // Unkey, whatever the pedal says
    totActive = false;
    totLockedOut = true;           // Must release pedal to re-arm
    buzzerBeep(700);
    Serial.println("TOT: time-out, F13 released. Release pedal to reset.");
    return;
  }
  uint32_t remainMs = limitMs - elapsedMs;
  if (remainMs <= TOT_WARN_SECONDS * 1000UL &&
      (totNextBeepMs == 0 || millis() >= totNextBeepMs)) {
    buzzerBeep(120);
    // Beep every 5s in the warning window, every 1s in the last 5s.
    totNextBeepMs = millis() + (remainMs <= 5000 ? 1000 : 5000);
    Serial.print("TOT warning: ");
    Serial.print(remainMs / 1000);
    Serial.println("s left");
  }
}
// ----------------------------------------

void setup() {
  pinMode(FOOT_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  buzzerOff();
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

  Serial.print("Foot Switch PTT Full ready. Mode: ");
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
  updateTOT(currentMode == MODE_HOLD_F13 && !ignoreCurrentPress);
  delay(1);
}
