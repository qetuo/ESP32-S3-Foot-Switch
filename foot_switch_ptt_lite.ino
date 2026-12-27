/*
  Foot Switch PTT for Windows
  Board: ESP32-S3 Super Mini (ESP32-S3FH4R2, e.g. QIQIAZI Amazon listing)

  Wiring:
    Foot switch plug tip    -> pad "4" (GPIO4)
    Foot switch plug sleeve -> pad "GND"
    Ring (if TRS plug)      -> leave unconnected

  Arduino IDE settings:
    Board:             ESP32S3 Dev Module
    USB Mode:          USB-OTG (TinyUSB)
    USB CDC On Boot:   Enabled
    Flash Size:        4MB (32Mb)
    PSRAM:             QSPI PSRAM

  Behaviour:
    Pedal pressed  -> F13 key-down, onboard LED red
    Pedal released -> F13 key-up,   onboard LED off

  F13 is a real Windows key that normal keyboards don't have,
  so bind your app's push-to-talk to F13 by stepping on the pedal
  while its keybind recorder is listening.

  NEW in v1.2 (from v1.1_tot): a pedal already down at plug-in is
    ignored until it is released and pressed again, so a stuck
    pedal cannot key the transmitter at boot (matches v3+).
  NEW in v1.1 (from v1): transmit time-out timer (TOT) + buzzer.
    F13 hold mode only -- tap mute modes are never timed.
    Default: warning beeps start 15s before a 120s limit; at the
    limit F13 is released for you and the pedal must be released
    before it will key again. Set TOT_SECONDS = 0 to disable.
    Buzzer on GPIO5. A tiny 2-pin motherboard speaker is
    usually a PASSIVE magnetic speaker (often 8-16 ohm): do NOT
    wire it straight to a GPIO, that draws far too much current.
    Drive it through an NPN transistor (2N2222/BC337): GPIO5
    -> 1k resistor -> base, emitter -> GND, speaker between
    5V (or 3V3) and collector, plus a flyback diode (1N4148)
    across the speaker, stripe toward 5V. A piezo buzzer is
    high-impedance and can run GPIO5 -> 100 ohm -> piezo -> GND.
    BUZZER_ACTIVE = false suits passive speaker/piezo (tone);
    set true only for an active buzzer with built-in oscillator.
    No buzzer wired? Set BUZZER_ENABLED = false; TOT still works
    and the LED blinks during warning/lockout.

  RELEASE: Lite edition (from v1.2_tot). F13 hold-to-talk only,
    with transmit time-out timer + buzzer warning. No mode
    button, no mute modes, no external LEDs. For operators who
    just want a pedal. Full edition adds the rest.
*/

#include "USB.h"
#include "USBHIDKeyboard.h"

#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE == 1
#error "Set Tools > USB Mode to 'USB-OTG (TinyUSB)' before uploading this sketch."
#endif

// ---------- Configuration ----------
constexpr uint8_t FOOT_PIN = 4;        // Pad labelled "4" on the board
constexpr uint8_t PTT_KEY = 0x68;      // Raw HID usage code for F13
                                       // F14 = 0x69, F15 = 0x6A, ... F24 = 0x73
constexpr uint32_t DEBOUNCE_MS = 25;   // Switch must be stable this long
constexpr bool SWITCH_ACTIVE_LOW = true;

// ---------- Transmit time-out timer (TOT), F13 mode only ----------
constexpr uint8_t BUZZER_PIN = 5;
constexpr uint32_t TOT_SECONDS = 120;       // 0 = TOT disabled
constexpr uint32_t TOT_WARN_SECONDS = 15;   // Warn this long before cutoff
constexpr bool BUZZER_ENABLED = true;
constexpr bool BUZZER_ACTIVE = false;  // false = passive speaker/piezo (tone)
constexpr uint16_t BUZZER_FREQ_HZ = 2000;
// ------------------------------------------------------------------
int totLedBlink();  // Forward declaration (defined with TOT code below)
// true  = normally-open switch: pressed connects GPIO4 to GND (most pedals)
// false = normally-closed switch: pressed disconnects GPIO4 from GND
// -----------------------------------

USBHIDKeyboard Keyboard;

bool stablePressed = false;
bool lastReading = false;
bool ignoreCurrentPress = false;  // Pedal down at boot: swallow it
uint32_t lastChangeMs = 0;

bool readPedal() {
  bool pressed = (digitalRead(FOOT_PIN) == LOW);
  return SWITCH_ACTIVE_LOW ? pressed : !pressed;
}

void setLed(bool on) {
  // Onboard RGB LED is on GPIO48 / RGB_BUILTIN on the S3 Super Mini.
  if (on) {
    rgbLedWrite(RGB_BUILTIN, 40, 0, 0);  // red while talking
  } else {
    rgbLedWrite(RGB_BUILTIN, 0, 0, 0);   // off
  }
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

  Serial.begin(115200);

  USB.manufacturerName("DIY");
  USB.productName("Foot Switch PTT");
  USB.serialNumber("FOOTPTT001");  // Unique serial so Windows re-reads the name
                                   // instead of reusing a cached ESP32 entry

  Keyboard.begin();
  USB.begin();

  Keyboard.releaseAll();  // Start from a known "nothing pressed" state
  setLed(false);

  lastReading = readPedal();
  lastChangeMs = millis();
  stablePressed = lastReading;
  if (stablePressed) ignoreCurrentPress = true;

  Serial.println("Foot Switch PTT Lite ready. Bind your app's PTT to F13.");
}

void loop() {
  bool reading = readPedal();

  // Restart the debounce timer whenever the raw reading changes.
  if (reading != lastReading) {
    lastReading = reading;
    lastChangeMs = millis();
  }

  // Accept the new state only once it has been stable long enough.
  if (millis() - lastChangeMs >= DEBOUNCE_MS && stablePressed != lastReading) {
    stablePressed = lastReading;

    if (stablePressed && !ignoreCurrentPress) {
      Keyboard.pressRaw(PTT_KEY);
      setLed(true);
      Serial.println("PTT pressed (F13 down)");
    } else if (ignoreCurrentPress) {
      ignoreCurrentPress = false;
      setLed(false);
      Serial.println("Pedal was down at boot; ignored until re-pressed");
    } else {
      Keyboard.releaseRaw(PTT_KEY);
      setLed(false);
      Serial.println("PTT released (F13 up)");
    }
  }

  updateTOT(!ignoreCurrentPress);
  { int b = totLedBlink(); if (b >= 0) setLed(b == 1); }
  delay(1);
}
