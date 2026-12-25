/*
  Foot Switch PTT v2 for Windows
  Board: ESP32-S3 Super Mini (ESP32-S3FH4R2, e.g. QIQIAZI Amazon listing)
  Same wiring and Arduino settings as v1 -- nothing to rewire.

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
    v1 holds F13 while the pedal is down. That is the right mode when
    your app lets you bind push-to-talk to a key (Discord, most radio /
    SDR software). Some apps won't record F13, or only offer a fixed
    mute shortcut. For those, pick a tap-to-toggle mode below instead:
    one step sends the app's mute shortcut, the next step sends it again.

  Modes (set MODE, re-upload, done):
    MODE_HOLD_F13          Hold pedal = F13 down. Bind PTT to F13.
    MODE_TAP_CTRL_SHIFT_M  Tap pedal = Ctrl+Shift+M.
                           Default mute toggle in Teams and Discord.
    MODE_TAP_ALT_A         Tap pedal = Alt+A.
                           Default mute toggle in Zoom.

  LED:
    Hold mode: red while the pedal is down.
    Tap modes: red while the sketch believes you are UNMUTED.
               It cannot read the app's real mute state, so if you also
               click mute in the app the LED can get out of sync.
               Fix: hold the pedal down for 2 seconds -- that flips
               the LED without sending anything.
*/

#include "USB.h"
#include "USBHIDKeyboard.h"

#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE == 1
#error "Set Tools > USB Mode to 'USB-OTG (TinyUSB)' before uploading this sketch."
#endif

// ---------- Configuration ----------
enum Mode : uint8_t {
  MODE_HOLD_F13,
  MODE_TAP_CTRL_SHIFT_M,
  MODE_TAP_ALT_A,
};

constexpr Mode MODE = MODE_HOLD_F13;   // <-- change this one line

constexpr uint8_t FOOT_PIN = 4;        // Pad labelled "4" on the board
constexpr uint8_t PTT_KEY = 0x68;      // Raw HID usage code for F13
constexpr uint32_t DEBOUNCE_MS = 25;   // Switch must be stable this long
constexpr uint32_t RESYNC_HOLD_MS = 2000;  // Tap modes: hold to flip LED only
constexpr bool SWITCH_ACTIVE_LOW = true;
// true  = normally-open switch: pressed connects GPIO4 to GND (most pedals)
// false = normally-closed switch: pressed disconnects GPIO4 from GND
// -----------------------------------

USBHIDKeyboard Keyboard;

bool stablePressed = false;
bool lastReading = false;
uint32_t lastChangeMs = 0;
uint32_t pressedSinceMs = 0;
bool resyncDone = false;
bool believedUnmuted = false;  // Tap modes only; starts muted (LED off)

bool readPedal() {
  bool pressed = (digitalRead(FOOT_PIN) == LOW);
  return SWITCH_ACTIVE_LOW ? pressed : !pressed;
}

void setLed(bool on) {
  // Onboard RGB LED is on GPIO48 / RGB_BUILTIN on the S3 Super Mini.
  if (on) {
    rgbLedWrite(RGB_BUILTIN, 40, 0, 0);  // red
  } else {
    rgbLedWrite(RGB_BUILTIN, 0, 0, 0);   // off
  }
}

void sendMuteToggle() {
  if (MODE == MODE_TAP_CTRL_SHIFT_M) {
    Keyboard.press(KEY_LEFT_CTRL);
    Keyboard.press(KEY_LEFT_SHIFT);
    Keyboard.press('m');
  } else {  // MODE_TAP_ALT_A
    Keyboard.press(KEY_LEFT_ALT);
    Keyboard.press('a');
  }
  delay(30);               // Give the app time to see the chord
  Keyboard.releaseAll();
}

void onPedalDown() {
  pressedSinceMs = millis();
  resyncDone = false;
  if (MODE == MODE_HOLD_F13) {
    Keyboard.pressRaw(PTT_KEY);
    setLed(true);
    Serial.println("PTT pressed (F13 down)");
  }
  // Tap modes act on release, so a long hold can mean "resync LED"
  // instead of sending a toggle you didn't want.
}

void onPedalUp() {
  if (MODE == MODE_HOLD_F13) {
    Keyboard.releaseRaw(PTT_KEY);
    setLed(false);
    Serial.println("PTT released (F13 up)");
    return;
  }
  if (resyncDone) return;  // That hold already flipped the LED only.
  sendMuteToggle();
  believedUnmuted = !believedUnmuted;
  setLed(believedUnmuted);
  Serial.println(believedUnmuted ? "Mute toggled: now unmuted (assumed)"
                                 : "Mute toggled: now muted (assumed)");
}

void setup() {
  pinMode(FOOT_PIN, INPUT_PULLUP);

  Serial.begin(115200);

  USB.manufacturerName("DIY");
  USB.productName("Foot Switch PTT");
  USB.serialNumber("FOOTPTT001");  // Same serial as v1: Windows keeps
                                   // treating it as the same device

  Keyboard.begin();
  USB.begin();

  Keyboard.releaseAll();  // Start from a known "nothing pressed" state
  setLed(false);

  lastReading = readPedal();
  lastChangeMs = millis();
  stablePressed = lastReading;

  Serial.println("Foot Switch PTT v2 ready.");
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
      onPedalDown();
    } else {
      onPedalUp();
    }
  }

  // Tap modes: a 2-second hold flips the LED without sending a toggle,
  // for when the LED and the app's real mute state disagree.
  if (MODE != MODE_HOLD_F13 && stablePressed && !resyncDone &&
      millis() - pressedSinceMs >= RESYNC_HOLD_MS) {
    resyncDone = true;
    believedUnmuted = !believedUnmuted;
    setLed(believedUnmuted);
    Serial.println("LED resynced (nothing sent)");
  }

  delay(1);
}
