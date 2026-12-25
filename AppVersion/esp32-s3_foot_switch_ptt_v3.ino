/*
  Foot Switch PTT v3 for Windows -- hardware mode selector edition
  Board: ESP32-S3 Super Mini (ESP32-S3FH4R2, e.g. QIQIAZI Amazon listing)

  What's new in v3:
    v2 picked its mode with one line of code and a re-upload.
    v3 reads an SP3T (on/on/on) selector switch instead, so you can
    flip between modes at will -- no re-upload, no reset. The pedal
    wiring and Arduino settings are unchanged from v1/v2.

  Wiring:
    Foot switch plug tip    -> pad "4" (GPIO4)
    Foot switch plug sleeve -> pad "GND"
    Ring (if TRS plug)      -> leave unconnected

    SP3T selector common    -> pad "GND"
    SP3T throw 1            -> pad "5" (GPIO5)  = Hold F13
    SP3T throw 2            -> pad "6" (GPIO6)  = Tap Ctrl+Shift+M
    SP3T throw 3            -> pad "7" (GPIO7)  = Tap Alt+A

    No selector wired? Also fine: with nothing pulling GPIO5/6/7 low,
    the sketch defaults to Hold F13, exactly like v1/v2.

    Selector notes:
      - Use a plain SP3T on/on/on switch (slide, toggle, or rotary).
        Find its common terminal with a multimeter on continuity:
        the common connects to a different throw in each position.
      - GPIO5/6/7 are safe choices on this board: broken out, not
        USB pins (19/20), not strapping pins (0/3/45/46).
      - No resistors needed; the sketch uses the internal pull-ups,
        and the selector just pulls one pin to GND.
      - Label the three positions on the enclosure. Future you will
        not remember which throw was which.

  Modes:
    Hold F13        Hold pedal = F13 down. Bind PTT to F13.
                    (Discord, most radio / SDR software.)
    Tap Ctrl+Shift+M  Tap pedal = Ctrl+Shift+M.
                    Default mute toggle in Teams and Discord.
    Tap Alt+A       Tap pedal = Alt+A.
                    Default mute toggle in Zoom.

  Switching modes:
    - Live: flip the selector any time. The new mode takes effect
      after the switch settles (~50 ms).
    - Safe mid-press: flipping the selector while the pedal is down
      releases everything and ignores that press until you let go,
      so F13 can never stick and a tap can't fire by accident.
    - Between positions (or a make-before-break switch mid-flip),
      the sketch simply keeps the current mode until exactly one
      throw is grounded again.

  LED:
    On a mode change it flashes the new mode's color briefly:
      blue = Hold F13, purple = Ctrl+Shift+M, amber = Alt+A.
    After that:
      Hold mode: red while the pedal is down.
      Tap modes: red while the sketch believes you are UNMUTED.
                 It cannot read the app's real mute state, so if you
                 also click mute in the app the LED can get out of
                 sync. Fix: hold the pedal down for 2 seconds --
                 that flips the LED without sending anything.
                 Each tap mode remembers its own believed state.

  Arduino IDE settings:
    Board:             ESP32S3 Dev Module
    USB Mode:          USB-OTG (TinyUSB)
    USB CDC On Boot:   Enabled
    Flash Size:        4MB (32Mb)
    PSRAM:             QSPI PSRAM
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

constexpr uint8_t FOOT_PIN = 4;        // Pad labelled "4" on the board
constexpr uint8_t SELECT_PINS[3] = {5, 6, 7};
// SELECT_PINS[0] grounded = Hold F13
// SELECT_PINS[1] grounded = Tap Ctrl+Shift+M
// SELECT_PINS[2] grounded = Tap Alt+A

constexpr uint8_t PTT_KEY = 0x68;      // Raw HID usage code for F13
constexpr uint32_t DEBOUNCE_MS = 25;   // Pedal must be stable this long
constexpr uint32_t SELECT_DEBOUNCE_MS = 50;  // Selector settle time
constexpr uint32_t RESYNC_HOLD_MS = 2000;    // Tap modes: hold = flip LED only
constexpr uint32_t MODE_FLASH_MS = 600;      // LED mode-color flash length
constexpr bool SWITCH_ACTIVE_LOW = true;
// true  = normally-open switch: pressed connects GPIO4 to GND (most pedals)
// false = normally-closed switch: pressed disconnects GPIO4 from GND
// -----------------------------------

USBHIDKeyboard Keyboard;

Mode currentMode = MODE_HOLD_F13;
Mode pendingMode = MODE_HOLD_F13;
uint32_t pendingSinceMs = 0;
bool pendingValid = false;

bool stablePressed = false;
bool lastReading = false;
uint32_t lastChangeMs = 0;
uint32_t pressedSinceMs = 0;
bool resyncDone = false;
bool ignoreCurrentPress = false;  // Mode flipped mid-press: swallow it
bool believedUnmuted[3] = {false, false, false};  // Per tap mode

uint32_t modeFlashUntilMs = 0;
int16_t ledR = -1, ledG = -1, ledB = -1;  // Cache: -1 = nothing shown yet

const char *modeName(Mode mode) {
  switch (mode) {
    case MODE_HOLD_F13:        return "Hold F13";
    case MODE_TAP_CTRL_SHIFT_M: return "Tap Ctrl+Shift+M";
    case MODE_TAP_ALT_A:       return "Tap Alt+A";
  }
  return "?";
}

bool readPedal() {
  bool pressed = (digitalRead(FOOT_PIN) == LOW);
  return SWITCH_ACTIVE_LOW ? pressed : !pressed;
}

// Returns true and sets `mode` when exactly one selector throw is
// grounded. Zero grounded (between positions / no selector wired) or
// several grounded (make-before-break mid-flip) returns false.
bool readSelector(Mode &mode) {
  int grounded = -1;
  for (int i = 0; i < 3; i++) {
    if (digitalRead(SELECT_PINS[i]) == LOW) {
      if (grounded >= 0) return false;  // More than one: mid-flip
      grounded = i;
    }
  }
  if (grounded < 0) return false;
  mode = static_cast<Mode>(grounded);
  return true;
}

void showLed(uint8_t r, uint8_t g, uint8_t b) {
  if (r == ledR && g == ledG && b == ledB) return;
  ledR = r; ledG = g; ledB = b;
  // Onboard RGB LED is on GPIO48 / RGB_BUILTIN on the S3 Super Mini.
  rgbLedWrite(RGB_BUILTIN, r, g, b);
}

void refreshLed() {
  if (millis() < modeFlashUntilMs) {
    switch (currentMode) {
      case MODE_HOLD_F13:         showLed(0, 0, 40);  break;  // blue
      case MODE_TAP_CTRL_SHIFT_M: showLed(30, 0, 40); break;  // purple
      case MODE_TAP_ALT_A:        showLed(40, 18, 0); break;  // amber
    }
    return;
  }
  bool on;
  if (currentMode == MODE_HOLD_F13) {
    on = stablePressed && !ignoreCurrentPress;
  } else {
    on = believedUnmuted[currentMode];
  }
  if (on) showLed(40, 0, 0);  // red
  else    showLed(0, 0, 0);   // off
}

void applyMode(Mode mode) {
  currentMode = mode;
  Keyboard.releaseAll();  // Nothing can stick across a mode change
  if (stablePressed) ignoreCurrentPress = true;
  modeFlashUntilMs = millis() + MODE_FLASH_MS;
  Serial.print("Mode: ");
  Serial.println(modeName(currentMode));
}

void updateSelector() {
  Mode candidate;
  if (!readSelector(candidate)) {
    pendingValid = false;  // Between positions: keep current mode
    return;
  }
  if (candidate == currentMode) {
    pendingValid = false;
    return;
  }
  if (!pendingValid || candidate != pendingMode) {
    pendingMode = candidate;
    pendingSinceMs = millis();
    pendingValid = true;
    return;
  }
  if (millis() - pendingSinceMs >= SELECT_DEBOUNCE_MS) {
    pendingValid = false;
    applyMode(candidate);
  }
}

void sendMuteToggle() {
  if (currentMode == MODE_TAP_CTRL_SHIFT_M) {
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
  if (currentMode == MODE_HOLD_F13) {
    Keyboard.pressRaw(PTT_KEY);
    Serial.println("PTT pressed (F13 down)");
  }
  // Tap modes act on release, so a long hold can mean "resync LED"
  // instead of sending a toggle you didn't want.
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
  if (resyncDone) return;  // That hold already flipped the LED only.
  sendMuteToggle();
  believedUnmuted[currentMode] = !believedUnmuted[currentMode];
  Serial.println(believedUnmuted[currentMode]
                     ? "Mute toggled: now unmuted (assumed)"
                     : "Mute toggled: now muted (assumed)");
}

void setup() {
  pinMode(FOOT_PIN, INPUT_PULLUP);
  for (int i = 0; i < 3; i++) pinMode(SELECT_PINS[i], INPUT_PULLUP);

  Serial.begin(115200);

  USB.manufacturerName("DIY");
  USB.productName("Foot Switch PTT");
  USB.serialNumber("FOOTPTT001");  // Same serial as v1/v2: Windows keeps
                                   // treating it as the same device

  Keyboard.begin();
  USB.begin();

  Keyboard.releaseAll();  // Start from a known "nothing pressed" state

  // Start in whatever mode the selector already points at; with no
  // selector wired this stays Hold F13.
  Mode initial;
  if (readSelector(initial)) currentMode = initial;
  modeFlashUntilMs = millis() + MODE_FLASH_MS;

  lastReading = readPedal();
  lastChangeMs = millis();
  stablePressed = lastReading;
  if (stablePressed) ignoreCurrentPress = true;  // Pedal held at boot

  Serial.print("Foot Switch PTT v3 ready. Mode: ");
  Serial.println(modeName(currentMode));
}

void loop() {
  updateSelector();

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
