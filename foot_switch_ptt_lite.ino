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
    USB Firmware CDC On Boot: Enabled
    Flash Size:        4MB (32Mb)
    PSRAM: QSPI PSRAM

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
    before it will key again. Serial `tot off` disables it.
    Buzzer on GPIO5. A tiny 2-pin motherboard speaker is
    usually a PASSIVE magnetic speaker (often 8-16 ohm): do NOT
    wire it straight to a GPIO, that draws far too much current.
    Drive it through an NPN transistor (2N2222/BC337): GPIO5
    -> 470 ohm resistor -> base, emitter -> GND, speaker
    in series with a 47 ohm resistor (1/2W preferred)
    between 5V and collector, plus a flyback diode (1N4148)
    across the speaker, stripe toward 5V. A piezo buzzer is
    high-impedance and can run GPIO5 -> 100 ohm -> piezo -> GND.
    BUZZER_ACTIVE = false suits passive speaker/piezo (tone);
    set true only for an active buzzer with built-in oscillator.
    No buzzer wired? Serial `buzzer off`; TOT still works
    and the LED blinks during warning/lockout.

  RELEASE: Lite edition (from v1.2_tot). F13 hold-to-talk only,
    with transmit time-out timer + buzzer warning. No mode
    button, no mute modes, no external LEDs. For operators who
    just want a pedal. Full edition adds the rest.

  Serial configuration: type `help` in Serial Monitor (115200).
    TOT/warn times, buzzer, roger beep (off default), ID reminder
    (off default), PTT key F13-F24, callsign Morse LED flash.
    Settings save to flash. (No encoder in Lite -- that is a
    Full/display-edition feature; TOT is set over serial here.)
*/

#include "USB.h"
#include "USBHIDKeyboard.h"
#include <Preferences.h>
Preferences prefs;

#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE == 1
#error "Set Tools > USB Mode to 'USB-OTG (TinyUSB)' before uploading this sketch."
#endif

// ---------- Configuration ----------
constexpr uint8_t FOOT_PIN = 4;        // Pad labelled "4" on the board
constexpr uint32_t DEBOUNCE_MS = 25;   // Switch must be stable this long
constexpr bool SWITCH_ACTIVE_LOW = true;

// ---------- Transmit time-out timer (TOT), F13 mode only ----------
constexpr uint8_t BUZZER_PIN = 5;
// Live settings (serial-configurable, saved to flash):
uint32_t cfgTotSeconds = 120, cfgWarnSeconds = 15, cfgIdMinutes = 10;
bool cfgBuzzer = true, cfgRoger = false, cfgIdRemind = false;
uint8_t cfgPttKey = 0x68;  // F13 raw HID usage; serial `key f13..f24`
char cfgCallsign[7] = "";  // Or preset here, e.g. "W1AW" (max 6 chars); serial `id` overrides
constexpr bool BUZZER_ACTIVE = false;  // false = passive speaker/piezo (tone)
constexpr uint16_t BUZZER_FREQ_HZ = 2000;
// ------------------------------------------------------------------
int totLedBlink();  // Forward declaration (defined with TOT code below)
bool ledAnnounceActive();   // Morse/blink using onboard LED (below)
void onboardLedOverridden();  // Morse/blink wrote onboard LED directly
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
  if (!cfgBuzzer) return;
  if (BUZZER_ACTIVE) digitalWrite(BUZZER_PIN, HIGH);
  else tone(BUZZER_PIN, BUZZER_FREQ_HZ);
  buzzerUntilMs = millis() + ms;
}
// -1 = LED normal, 0 = blink off phase, 1 = blink red phase.
int totLedBlink() {
  if (cfgTotSeconds == 0) return -1;
  if (totLockedOut) return (millis() / 250) % 2 ? 1 : 0;
  if (totActive) {
    uint32_t elapsed = (millis() - totStartMs) / 1000;
    if (elapsed + cfgWarnSeconds >= cfgTotSeconds)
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
  if (!f13ModeActive || cfgTotSeconds == 0 || totLockedOut) {
    totActive = false;
    return;
  }
  if (!totActive) {
    totActive = true;
    totStartMs = millis();
    totNextBeepMs = 0;
  }
  uint32_t elapsedMs = millis() - totStartMs;
  uint32_t limitMs = cfgTotSeconds * 1000UL;
  if (elapsedMs >= limitMs) {
    Keyboard.releaseRaw(cfgPttKey);  // Unkey, whatever the pedal says
    totActive = false;
    totLockedOut = true;           // Must release pedal to re-arm
    buzzerBeep(700);
    Serial.println("TOT: time-out, PTT key released. Release pedal to reset.");
    return;
  }
  uint32_t remainMs = limitMs - elapsedMs;
  if (remainMs <= cfgWarnSeconds * 1000UL &&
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


// ---------- Serial configuration + extras ----------
// Settings live in NVS flash and survive power loss. Defaults
// below apply on first run / after `reset`. Type `help` in the
// Serial Monitor (115200 baud, newline ending) for commands.
// ID reminder and roger beep are OFF by default.
bool txSinceReminder = false;
uint32_t lastReminderMs = 0;
bool prevF13Active = false;

void saveSettings() {
  prefs.putUInt("tot", cfgTotSeconds);
  prefs.putUInt("warn", cfgWarnSeconds);
  prefs.putUInt("idmin", cfgIdMinutes);
  prefs.putBool("buzz", cfgBuzzer);
  prefs.putBool("roger", cfgRoger);
  prefs.putBool("idr", cfgIdRemind);
  prefs.putUChar("key", cfgPttKey);
  prefs.putString("call", cfgCallsign);
}
void loadSettings() {
  cfgTotSeconds = prefs.getUInt("tot", cfgTotSeconds);
  cfgWarnSeconds = prefs.getUInt("warn", cfgWarnSeconds);
  cfgIdMinutes = prefs.getUInt("idmin", cfgIdMinutes);
  cfgBuzzer = prefs.getBool("buzz", cfgBuzzer);
  cfgRoger = prefs.getBool("roger", cfgRoger);
  cfgIdRemind = prefs.getBool("idr", cfgIdRemind);
  cfgPttKey = prefs.getUChar("key", cfgPttKey);
  // Reject out-of-range saved values rather than trusting flash blindly.
  if (cfgTotSeconds > 3600) cfgTotSeconds = 120;
  if (cfgWarnSeconds > 600) cfgWarnSeconds = 15;
  if (cfgIdMinutes < 1 || cfgIdMinutes > 120) cfgIdMinutes = 10;
  if (cfgPttKey < 0x68 || cfgPttKey > 0x73) cfgPttKey = 0x68;
  String c = prefs.getString("call", cfgCallsign);  // Code preset = first-run default
  c.toCharArray(cfgCallsign, sizeof(cfgCallsign));
  lastReminderMs = millis();
}
void showSettings() {
  Serial.println("--- settings (saved to flash) ---");
  Serial.print("tot "); Serial.println(cfgTotSeconds ? String(cfgTotSeconds) + "s" : "off");
  Serial.print("warn "); Serial.print(cfgWarnSeconds); Serial.println("s");
  Serial.print("buzzer "); Serial.println(cfgBuzzer ? "on" : "off");
  Serial.print("roger "); Serial.println(cfgRoger ? "on" : "off");
  Serial.print("idremind "); Serial.print(cfgIdRemind ? "on " : "off ");
  Serial.print(cfgIdMinutes); Serial.println("min");
  Serial.print("key F"); Serial.println(13 + (cfgPttKey - 0x68));
  Serial.print("id "); Serial.println(cfgCallsign[0] ? cfgCallsign : "(none)");
}

// Morse flash of cfgCallsign on the onboard LED, non-blocking.
String morsePattern = "";
size_t morseIdx = 0;
uint32_t morseNextMs = 0;
bool morseOn = false;
const char *morseFor(char c) {
  switch (c) {
    case 'A': return ".-"; case 'B': return "-..."; case 'C': return "-.-.";
    case 'D': return "-.."; case 'E': return "."; case 'F': return "..-.";
    case 'G': return "--."; case 'H': return "...."; case 'I': return "..";
    case 'J': return ".---"; case 'K': return "-.-"; case 'L': return ".-..";
    case 'M': return "--"; case 'N': return "-."; case 'O': return "---";
    case 'P': return ".--."; case 'Q': return "--.-"; case 'R': return ".-.";
    case 'S': return "..."; case 'T': return "-"; case 'U': return "..-";
    case 'V': return "...-"; case 'W': return ".--"; case 'X': return "-..-";
    case 'Y': return "-.--"; case 'Z': return "--..";
    case '1': return ".----"; case '2': return "..---"; case '3': return "...--";
    case '4': return "....-"; case '5': return "....."; case '6': return "-....";
    case '7': return "--..."; case '8': return "---.."; case '9': return "----.";
    case '0': return "-----"; case '/': return "-..-.";
    default: return "";
  }
}
void startMorse() {
  morsePattern = "";
  for (int i = 0; cfgCallsign[i]; i++) {
    char c = cfgCallsign[i];
    if (c >= 'a' && c <= 'z') c -= 32;
    morsePattern += morseFor(c);
    morsePattern += " ";
  }
  morseIdx = 0; morseOn = false; morseNextMs = millis();
}
void updateMorse() {
  if (!morsePattern.length()) return;
  if (stablePressed) {
    morsePattern = "";
    // Pedal down = transmitting: restore red, don't blank the LED.
    if (!ignoreCurrentPress) rgbLedWrite(RGB_BUILTIN, 40, 0, 0);
    else rgbLedWrite(RGB_BUILTIN, 0, 0, 0);
    onboardLedOverridden();
    return;
  }
  if (millis() < morseNextMs) return;
  const uint32_t DOT = 90;
  if (morseOn) {
    rgbLedWrite(RGB_BUILTIN, 0, 0, 0);
    morseOn = false;
    morseNextMs = millis() + DOT;
    morseIdx++;
    return;
  }
  if (morseIdx >= morsePattern.length()) {
    morsePattern = ""; onboardLedOverridden(); return;
  }
  char c = morsePattern[morseIdx];
  if (c == ' ') { morseIdx++; morseNextMs = millis() + DOT * 2; return; }
  rgbLedWrite(RGB_BUILTIN, 0, 30, 30);
  morseOn = true;
  morseNextMs = millis() + (c == '-' ? DOT * 3 : DOT);
}

// Blink-count announce: N short flashes,
// one long flash for TOT off. Non-blocking.
int blinkLeft = 0;
uint32_t blinkNextMs = 0;
bool blinkOn = false, blinkLong = false;
void announceBlinks(int n) {
  blinkLong = (n == 0);
  blinkLeft = blinkLong ? 1 : n;
  blinkOn = false;
  blinkNextMs = millis();
}
bool ledAnnounceActive() {
  // Blink announce pauses while transmitting, so it does not
  // own the onboard LED then -- the red TX indication does.
  return morsePattern.length() || (blinkLeft && !stablePressed);
}
void updateBlinks() {
  if (!blinkLeft || millis() < blinkNextMs) return;
  if (stablePressed && !ignoreCurrentPress) return;  // Keep red TX LED
  blinkOn = !blinkOn;
  rgbLedWrite(RGB_BUILTIN, blinkOn ? 40 : 0, blinkOn ? 25 : 0, 0);
  blinkNextMs = millis() + (blinkOn ? (blinkLong ? 600 : 150) : 150);
  if (!blinkOn) { blinkLeft--; if (!blinkLeft) onboardLedOverridden(); }
}

// Strict parsers: a typo must never silently change a setting --
// in particular `tot abc` must not disable the safety timer.
bool parseUintArg(const String &a, uint32_t lo, uint32_t hi, uint32_t &out) {
  if (!a.length() || a.length() > 10) return false;
  uint32_t v = 0;
  for (size_t i = 0; i < a.length(); i++) {
    char c = a[i];
    if (c < '0' || c > '9') return false;
    v = v * 10 + (c - '0');
    if (v > hi) return false;
  }
  if (v < lo) return false;
  out = v;
  return true;
}
bool parseOnOff(const String &a, bool &out) {
  if (a == "on") { out = true; return true; }
  if (a == "off") { out = false; return true; }
  return false;
}
// Changing the PTT key (or resetting) while the pedal is down would
// leave the old key stuck down in Windows: release everything first
// and swallow the rest of this press, like a mode change mid-press.
void releaseBeforeKeyChange() {
  if (stablePressed) {
    Keyboard.releaseAll();
    ignoreCurrentPress = true;
    prevF13Active = false;
  }
}
void handleCommand(String line) {
  line.trim();
  if (!line.length()) return;
  String cmd = line, arg = "";
  int sp = line.indexOf(' ');
  if (sp > 0) { cmd = line.substring(0, sp); arg = line.substring(sp + 1); arg.trim(); }
  cmd.toLowerCase();
  uint32_t v;
  bool b;
  if (cmd == "help") {
    Serial.println("Commands: show | tot <sec|off> | warn <sec> | buzzer on/off");
    Serial.println("roger on/off | idremind on/off | idmin <min> | key f13..f24");
    Serial.println("id <callsign, max 6> | morse | reset");
    return;
  } else if (cmd == "show") {
    showSettings(); return;
  } else if (cmd == "tot") {
    if (arg == "off" || arg == "0") cfgTotSeconds = 0;
    else if (parseUintArg(arg, 3, 3600, v)) cfgTotSeconds = v;
    else { Serial.println("tot must be off or 3..3600 seconds; unchanged"); return; }
    if (cfgTotSeconds && cfgWarnSeconds > cfgTotSeconds) {
      cfgWarnSeconds = cfgTotSeconds;
      Serial.println("warn lowered to match tot; set warn if you want less");
    }
  } else if (cmd == "warn") {
    if (!parseUintArg(arg, 0, 600, v)) {
      Serial.println("warn must be 0..600 seconds; unchanged"); return;
    }
    if (cfgTotSeconds && v > cfgTotSeconds) {
      Serial.println("warn must not exceed tot; unchanged"); return;
    }
    cfgWarnSeconds = v;
  } else if (cmd == "buzzer") {
    if (!parseOnOff(arg, b)) { Serial.println("buzzer on/off only; unchanged"); return; }
    cfgBuzzer = b;
  } else if (cmd == "roger") {
    if (!parseOnOff(arg, b)) { Serial.println("roger on/off only; unchanged"); return; }
    cfgRoger = b;
  } else if (cmd == "idremind") {
    if (!parseOnOff(arg, b)) { Serial.println("idremind on/off only; unchanged"); return; }
    cfgIdRemind = b;
    lastReminderMs = millis();
  } else if (cmd == "idmin") {
    if (!parseUintArg(arg, 1, 120, v)) {
      Serial.println("idmin must be 1..120 minutes; unchanged"); return;
    }
    cfgIdMinutes = v;
  } else if (cmd == "key") {
    arg.toLowerCase();
    if (arg.length() < 2 || arg[0] != 'f' ||
        !parseUintArg(arg.substring(1), 13, 24, v)) {
      Serial.println("key must be f13..f24; unchanged"); return;
    }
    releaseBeforeKeyChange();
    cfgPttKey = 0x68 + (v - 13);
  } else if (cmd == "id") {
    arg.toUpperCase();
    bool ok = arg.length() >= 1 && arg.length() <= 6;
    for (size_t i = 0; ok && i < arg.length(); i++) {
      char c = arg[i];
      ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/';
    }
    if (!ok) { Serial.println("id must be 1..6 letters/numbers/slash; unchanged"); return; }
    arg.toCharArray(cfgCallsign, sizeof(cfgCallsign));
    saveSettings(); showSettings(); startMorse(); return;
  } else if (cmd == "morse") {
    startMorse(); return;
  } else if (cmd == "reset") {
    releaseBeforeKeyChange();
    cfgTotSeconds = 120; cfgWarnSeconds = 15; cfgIdMinutes = 10;
    cfgBuzzer = true; cfgRoger = false; cfgIdRemind = false;
    cfgPttKey = 0x68; cfgCallsign[0] = '\0';
  } else {
    Serial.println("Unknown command, type help"); return;
  }
  saveSettings();
  showSettings();
}

void updateSerial() {
  static String buf = "";
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { handleCommand(buf); buf = ""; }
    else if (buf.length() < 40) buf += c;
  }
}
void onboardLedOverridden() {}  // Lite has no LED cache to invalidate
void updateExtras(bool f13ModeActive) {
  updateSerial();
  updateMorse();
  updateBlinks();
  bool tx = f13ModeActive && stablePressed && !totLockedOut;
  if (tx) txSinceReminder = true;
  // Roger beep on unkey (not on a TOT cutoff).
  if (cfgRoger && prevF13Active && !tx && !totLockedOut) buzzerBeep(60);
  prevF13Active = tx;
  // 10-minute ID reminder: only if you transmitted, off by default.
  if (cfgIdRemind && txSinceReminder && !stablePressed &&
      millis() - lastReminderMs >= cfgIdMinutes * 60000UL) {
    lastReminderMs = millis();
    txSinceReminder = false;
    buzzerBeep(120);
    announceBlinks(2);
    Serial.println("ID reminder");
  }
}
// ---------------------------------------------------

void setup() {
  pinMode(FOOT_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  buzzerOff();

  Serial.begin(115200);
  prefs.begin("footptt", false);
  loadSettings();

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

  Serial.println("Foot Switch PTT Lite ready. Type help for settings.");
  if (cfgCallsign[0]) startMorse();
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
      Keyboard.pressRaw(cfgPttKey);
      setLed(true);
      Serial.print("PTT pressed (F"); Serial.print(13 + (cfgPttKey - 0x68)); Serial.println(" down)");
    } else if (ignoreCurrentPress) {
      ignoreCurrentPress = false;
      setLed(false);
      Serial.println("Pedal was down at boot; ignored until re-pressed");
    } else {
      Keyboard.releaseRaw(cfgPttKey);
      setLed(false);
      Serial.print("PTT released (F"); Serial.print(13 + (cfgPttKey - 0x68)); Serial.println(" up)");
    }
  }

  updateExtras(!ignoreCurrentPress);
  updateTOT(!ignoreCurrentPress);
  { int b = totLedBlink(); if (b >= 0) setLed(b == 1); }
  delay(1);
}
