/*
  Foot Switch PTT v1.2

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

  Why v2 exists:
    Found Bug were windows wasnt showing device as name.
    Added USB.serialNumber

  Behaviour:
    Pedal pressed  -> F13 key-down, onboard LED red
    Pedal released -> F13 key-up,   onboard LED off

  F13 is a real Windows key that normal keyboards don't have,
  so bind your app's push-to-talk to F13 by stepping on the pedal
  while its keybind recorder is listening.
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
// true  = normally-open switch: pressed connects GPIO4 to GND (most pedals)
// false = normally-closed switch: pressed disconnects GPIO4 from GND
// -----------------------------------

USBHIDKeyboard Keyboard;

bool stablePressed = false;
bool lastReading = false;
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

void setup() {
  pinMode(FOOT_PIN, INPUT_PULLUP);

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

  Serial.println("Foot Switch PTT ready. Bind your app's PTT to F13.");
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

    if (stablePressed) {
      Keyboard.pressRaw(PTT_KEY);
      setLed(true);
      Serial.println("PTT pressed (F13 down)");
    } else {
      Keyboard.releaseRaw(PTT_KEY);
      setLed(false);
      Serial.println("PTT released (F13 up)");
    }
  }

  delay(1);
}
