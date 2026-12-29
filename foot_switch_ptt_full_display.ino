/*
  Foot Switch PTT Full -- DISPLAY edition (SSD1306 + EC11 menu)
  Board: ESP32-S3 Super Mini (ESP32-S3FH4R2)

  The display edition of Full: an SSD1306 OLED and an EC11
  rotary encoder replace the mode button and external LEDs.
  Turn to move, click to select/edit, long-press to go home
  (or reset stats on the Stats screen). Triple-click locks
  the menu; long-press on the home screen locks the pedal
  (saved to flash, survives replug). Four modes:
    1. Key hold (F13-F24 or Space, menu Key item)
    2. Tap Ctrl+Shift+M   (Teams/Discord mute, on release)
    3. Tap Alt+A          (Zoom mute, on release)
    4. Hardware/Radio PTT (optoisolated output, no key sent)
  Tap modes: 2s pedal hold resyncs believed-mute, sends
  nothing. TOT + buzzer, stats, and the ID reminder apply
  to the two transmit modes (key hold and radio), never to
  the tap mute modes. A pedal already down at plug-in is
  ignored until released and pressed again.

  SPACE KEY CAVEAT: Space is offered because some apps use
  it as push-to-talk and cannot bind F13. Unlike F13,
  holding Space also scrolls pages, types spaces, and
  activates focused buttons in whatever window has focus.
  F13 stays the default for that reason.

  LIBRARIES (install via Arduino IDE Library Manager):
    "Adafruit SSD1306" and its dependency "Adafruit GFX
    Library". Not needed if DISPLAY_ENABLED = 0 below.

  Wiring:
    Foot switch tip -> GPIO4, sleeve -> GND (ring unused)
    SSD1306 SDA -> GPIO1, SCL -> GPIO2, VCC -> 3V3,
      GND -> GND. I2C address 0x3C or 0x3D (probed at
      boot). SSD1306 only, 128x64 or 128x32: first boot
      asks the display size and whether to open settings
      (either answer saves to flash; serial `setup`
      re-runs it, serial `reset` also brings it back).
      SH1106 modules are NOT supported.
    EC11 A -> GPIO10, B -> GPIO11, push -> GPIO12,
      common -> GND. Internal pull-ups, no resistors.
      Optional 100nF caps A/B to GND if it skips steps.
    Buzzer GPIO9 (see below).
    Radio PTT opto: GPIO13 -> 330 ohm -> 4N25 pin 1
      (anode), pin 2 (cathode) -> GND; pin 5 (collector)
      -> 3.5mm jack tip, pin 4 (emitter) -> jack sleeve.
      Most radios key PTT by pulling the line to ground.
      Full isolation: no ground shared with the radio.
      4N25 suits ~50mA/30V PTT lines; for more, let the
      opto drive a small relay (same GPIO, same code).

  Buzzer: a tiny 2-pin motherboard speaker is usually a
  PASSIVE magnetic speaker (often 8-16 ohm; Benjamin's are
  12 ohm): never wire it straight to a GPIO. Drive it
  through an NPN transistor (2N2222/BC337; BC547/2N3904
  work with the limiter): GPIO9 -> 470 ohm -> base,
  emitter -> GND, speaker in series with 47 ohm (1/2W
  preferred) between the 5V pin and collector, 1N4148
  across the speaker, stripe toward 5V. Use 5V, not 3V3:
  3V3 powers the ESP32 and speaker pulses there risk
  brownout. A piezo buzzer is high-impedance: GPIO9 ->
  100 ohm -> piezo -> GND, no transistor. BUZZER_ACTIVE
  = false for passive speaker/piezo (tone); true only for
  an active buzzer with built-in oscillator.

  Arduino IDE settings (exact menu labels):
    Board: ESP32S3 Dev Module
    USB Mode: USB-OTG (TinyUSB)
    USB CDC On Boot: Enabled
    Flash Size: 4MB (32Mb)
    PSRAM: QSPI PSRAM        (not OPI -- can boot-loop)
    USB Firmware MSC On Boot: Disabled
    USB DFU On Boot: Disabled
  If the COM port vanishes after upload, hold BOOT, tap
  RESET, and it returns for reflashing.

  Serial configuration still works (115200, type `help`)
  as a fallback if the display is absent or dead.
  Settings save to flash and survive power loss.
*/

#include "USB.h"
#include "USBHIDKeyboard.h"
#include <Preferences.h>
#include <Wire.h>

#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE == 1
#error "Set Tools > USB Mode to 'USB-OTG (TinyUSB)' before uploading."
#endif

// ---------- Compile-time hardware choices ----------
#define DISPLAY_ENABLED 1     // 0 = no OLED fitted (serial only)
constexpr uint8_t FOOT_PIN = 4;
constexpr uint8_t BUZZER_PIN = 9;
constexpr uint8_t ENC_A_PIN = 10, ENC_B_PIN = 11, ENC_SW_PIN = 12;
constexpr uint8_t OPTO_PIN = 13;
constexpr uint8_t SDA_PIN = 1, SCL_PIN = 2;
// SSD1306 modules answer at 0x3C or 0x3D depending on how the
// board straps the SA0 pin; the sketch probes both at boot.
constexpr uint8_t OLED_ADDRS[] = {0x3C, 0x3D};
constexpr bool BUZZER_ACTIVE = false;
constexpr uint16_t BUZZER_FREQ_HZ = 2000;
constexpr uint32_t DEBOUNCE_MS = 25;
constexpr uint32_t RESYNC_HOLD_MS = 2000;
constexpr uint32_t LONG_PRESS_MS = 800;
// ---------------------------------------------------

#if DISPLAY_ENABLED
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Fonts/TomThumb.h>  // small font: 128x32 menu, 3 rows
// Height is a runtime first-boot choice, so the display
// object is constructed dynamically at the chosen height.
Adafruit_SSD1306 *display = nullptr;
bool displayOk = false;
uint8_t oledAddr = 0x3C;  // Address actually found at boot
#endif

enum Mode : uint8_t { MODE_KEY_HOLD, MODE_TAP_CTRL_SHIFT_M,
                      MODE_TAP_ALT_A, MODE_RADIO_PTT };
enum Screen : uint8_t { SCR_HOME, SCR_MENU, SCR_EDIT,
                        SCR_CALLSIGN, SCR_STATS, SCR_DIAG };

// Live settings (menu/serial-configurable, saved to flash).
uint32_t cfgTotSeconds = 120, cfgWarnSeconds = 15, cfgIdMinutes = 10;
bool cfgBuzzer = true, cfgRoger = false, cfgIdRemind = false;
bool cfgShowCall = false, cfgFlip = false, cfgPedalInv = false;
uint32_t cfgSbtSeconds = 30;               // 0 = off, 30, 60
uint8_t cfgPttKey = 0x68;                  // F13 usage; Space = 0x2C
char cfgCallsign[7] = "";  // Or preset here, e.g. "W1AW" (max 6 chars);
                           // menu/serial setting overrides once saved
bool cfgPedalLocked = false;
uint8_t cfgDispH = 64;      // 64 or 32, chosen at first boot
bool cfgSetupDone = false;  // first-boot questions answered
uint32_t totHits = 0;

USBHIDKeyboard Keyboard;
Preferences prefs;
Mode currentMode = MODE_KEY_HOLD;
Screen screen = SCR_HOME;
uint8_t menuCursor = 0;
bool settingsDirty = false;

// Pedal state
bool stablePressed = false, lastReading = false;
uint32_t lastChangeMs = 0, pressedSinceMs = 0;
bool resyncDone = false, ignoreCurrentPress = false;
bool believedUnmuted[4] = {false, false, false, false};
bool txActive = false;          // key held / opto on right now
uint32_t txStartMs = 0;
bool totLockedOut = false;
uint32_t totNextBeepMs = 0, buzzerUntilMs = 0;

// Stats (session; totHits persists in flash)
uint32_t statTx = 0, statMuteToggles = 0;
uint64_t statAirtimeMs = 0;
uint32_t statLongestMs = 0, lastTxMs = 0;
uint32_t bootMs = 0;

// ID reminder
bool idActive = false;
uint32_t idDueMs = 0;
uint16_t txSinceId = 0;
uint32_t flashUntilMs = 0;      // screen double-invert notice

// Display / locks
bool menuLocked = false;        // RAM only: replug restores menu
bool dispBlank = false;
uint32_t lastActivityMs = 0, blankSinceMs = 0;
bool cursorReverted = false;
int32_t encValue = 0;           // diagnostics test value
int8_t railBlinkDir = 0;        // menu rail triangle blink
uint32_t railBlinkUntilMs = 0;
// First-boot config state
enum FirstBoot : uint8_t { FB_NONE, FB_SIZE, FB_ASK };
FirstBoot fbStage = FB_NONE;
uint8_t fbSel = 0;  // size: 0=128x64 1=128x32; ask: 0=Yes 1=No

bool isTxMode() {
  return currentMode == MODE_KEY_HOLD || currentMode == MODE_RADIO_PTT;
}
const char *keyName() {
  static char buf[8];
  if (cfgPttKey == 0x2C) return "Space";
  snprintf(buf, sizeof(buf), "F%u", 13 + (cfgPttKey - 0x68));
  return buf;
}
const char *modeName() {
  switch (currentMode) {
    case MODE_KEY_HOLD: {
      static char buf[16];
      snprintf(buf, sizeof(buf), "%s hold", keyName());
      return buf;
    }
    case MODE_TAP_CTRL_SHIFT_M: return "Ctrl+Shift+M";
    case MODE_TAP_ALT_A: return "Alt+A";
    case MODE_RADIO_PTT: return "Radio PTT";
  }
  return "?";
}
bool readPedal() {
  bool low = (digitalRead(FOOT_PIN) == LOW);
  return cfgPedalInv ? !low : low;
}
void activity() {
  lastActivityMs = millis();
  if (dispBlank) { dispBlank = false; screen = SCR_HOME; }
}

// ---------- Settings ----------
void saveSettings() {
  prefs.putUInt("tot", cfgTotSeconds);
  prefs.putUInt("warn", cfgWarnSeconds);
  prefs.putUInt("idmin", cfgIdMinutes);
  prefs.putBool("buzz", cfgBuzzer);
  prefs.putBool("roger", cfgRoger);
  prefs.putBool("idr", cfgIdRemind);
  prefs.putBool("showcall", cfgShowCall);
  prefs.putBool("flip", cfgFlip);
  prefs.putBool("pedinv", cfgPedalInv);
  prefs.putUInt("sbt", cfgSbtSeconds);
  prefs.putUChar("key", cfgPttKey);
  prefs.putString("call", cfgCallsign);
  prefs.putBool("pedlock", cfgPedalLocked);
  prefs.putUInt("tothits", totHits);
  prefs.putUChar("mode", static_cast<uint8_t>(currentMode));
  prefs.putUChar("disph", cfgDispH);
  prefs.putBool("setupdone", cfgSetupDone);
  settingsDirty = false;
}
void loadSettings() {
  cfgTotSeconds = prefs.getUInt("tot", cfgTotSeconds);
  cfgWarnSeconds = prefs.getUInt("warn", cfgWarnSeconds);
  cfgIdMinutes = prefs.getUInt("idmin", cfgIdMinutes);
  cfgBuzzer = prefs.getBool("buzz", cfgBuzzer);
  cfgRoger = prefs.getBool("roger", cfgRoger);
  cfgIdRemind = prefs.getBool("idr", cfgIdRemind);
  cfgShowCall = prefs.getBool("showcall", cfgShowCall);
  cfgFlip = prefs.getBool("flip", cfgFlip);
  cfgPedalInv = prefs.getBool("pedinv", cfgPedalInv);
  cfgSbtSeconds = prefs.getUInt("sbt", cfgSbtSeconds);
  cfgPttKey = prefs.getUChar("key", cfgPttKey);
  cfgPedalLocked = prefs.getBool("pedlock", false);
  cfgDispH = prefs.getUChar("disph", 64);
  if (cfgDispH != 32 && cfgDispH != 64) cfgDispH = 64;
  cfgSetupDone = prefs.getBool("setupdone", false);
  totHits = prefs.getUInt("tothits", 0);
  // Reject out-of-range saved values rather than trusting flash.
  if (cfgTotSeconds > 3600) cfgTotSeconds = 120;
  if (cfgWarnSeconds > 600) cfgWarnSeconds = 15;
  if (cfgIdMinutes < 1 || cfgIdMinutes > 120) cfgIdMinutes = 10;
  if (cfgSbtSeconds != 0 && cfgSbtSeconds != 30 && cfgSbtSeconds != 60)
    cfgSbtSeconds = 30;
  if (!((cfgPttKey >= 0x68 && cfgPttKey <= 0x73) || cfgPttKey == 0x2C))
    cfgPttKey = 0x68;
  String c = prefs.getString("call", cfgCallsign);
  c.toCharArray(cfgCallsign, sizeof(cfgCallsign));
  uint8_t m = prefs.getUChar("mode", MODE_KEY_HOLD);
  currentMode = (m <= MODE_RADIO_PTT) ? static_cast<Mode>(m) : MODE_KEY_HOLD;
}

// ---------- Buzzer ----------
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

// ---------- Transmit output ----------
void txOn() {
  if (currentMode == MODE_KEY_HOLD) Keyboard.pressRaw(cfgPttKey);
  else if (currentMode == MODE_RADIO_PTT) digitalWrite(OPTO_PIN, HIGH);
  txActive = true;
  rgbLedWrite(RGB_BUILTIN, 40, 0, 0);
}
void txOff() {
  if (currentMode == MODE_KEY_HOLD) Keyboard.releaseRaw(cfgPttKey);
  if (currentMode == MODE_RADIO_PTT) digitalWrite(OPTO_PIN, LOW);
  txActive = false;
  rgbLedWrite(RGB_BUILTIN, 0, 0, 0);
}
void releaseAllOutputs() {
  Keyboard.releaseAll();
  digitalWrite(OPTO_PIN, LOW);
  txActive = false;
  rgbLedWrite(RGB_BUILTIN, 0, 0, 0);
}
// After a polarity change the pedal's interpreted state can
// flip without the pedal moving. Resync to the new reading
// and swallow it, so the menu stays usable to change it back
// instead of looking like a pedal held down forever.
void resyncPedalAfterPolarityChange() {
  releaseAllOutputs();
  lastReading = readPedal();
  stablePressed = lastReading;
  lastChangeMs = millis();
  ignoreCurrentPress = stablePressed;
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

// ---------- ID reminder ----------
// Countdown starts at the first transmission, never merely
// from enabling the option. A lone transmission in an
// interval needs no reminder (callsign at start/end covers
// it) and the countdown stops silently. Expiry during a
// transmission alerts right then and restarts the interval
// with that transmission as its first; expiry idle after
// 2+ transmissions alerts and starts the next interval,
// which stops silently if nothing is transmitted in it.
void idOnTxStart() {
  if (!cfgIdRemind) return;
  if (!idActive) {
    idActive = true;
    idDueMs = millis() + cfgIdMinutes * 60000UL;
  }
  txSinceId++;
}
void idAlert() {
  buzzerBeep(120);
  flashUntilMs = millis() + 1000;  // double invert over 1s
  activity();
  Serial.println("ID reminder");
}
void updateIdReminder() {
  if (!cfgIdRemind || !idActive) return;
  if ((int32_t)(millis() - idDueMs) < 0) return;
  if (txActive) {
    idAlert();
    txSinceId = 1;
    idDueMs = millis() + cfgIdMinutes * 60000UL;
  } else if (txSinceId >= 2) {
    idAlert();
    txSinceId = 0;
    idDueMs = millis() + cfgIdMinutes * 60000UL;
  } else {
    idActive = false;  // 0 or 1 transmission: stop silently
    txSinceId = 0;
  }
}

// ---------- Pedal events ----------
extern bool editingModeItem();  // menu section below
void onPedalDown() {
  pressedSinceMs = millis();
  if (fbStage != FB_NONE) {  // no transmitting during setup
    ignoreCurrentPress = true;
    return;
  }
  resyncDone = false;
  activity();
  if (cfgPedalLocked) {
    ignoreCurrentPress = true;
    Serial.println("Pedal pressed but locked");
    return;
  }
  if (screen != SCR_HOME && !editingModeItem()) {
    // Pedal in a menu: exit home, swallow this press.
    screen = SCR_HOME;
    ignoreCurrentPress = true;
    Serial.println("Menu exited, press swallowed");
    return;
  }
  if (screen != SCR_HOME) screen = SCR_HOME;  // mode picked: transmit
  ignoreCurrentPress = false;
  if (isTxMode()) {
    txStartMs = millis();
    totLockedOut = false;
    totNextBeepMs = 0;
    statTx++;
    idOnTxStart();
    txOn();
    Serial.print("TX on: "); Serial.println(modeName());
  }
}
void onPedalUp() {
  activity();
  if (ignoreCurrentPress) { ignoreCurrentPress = false; return; }
  if (isTxMode()) {
    uint32_t dur = millis() - txStartMs;
    if (totLockedOut && cfgTotSeconds)
      dur = cfgTotSeconds * 1000UL;
    lastTxMs = dur;
    statAirtimeMs += dur;
    if (dur > statLongestMs) statLongestMs = dur;
    bool wasCut = totLockedOut;
    if (txActive) txOff();
    totLockedOut = false;
    if (cfgRoger && !wasCut) buzzerBeep(60);
    Serial.println("TX off");
    return;
  }
  if (resyncDone) return;  // resync hold sends and counts nothing
  sendMuteToggle();
  believedUnmuted[currentMode] = !believedUnmuted[currentMode];
  statMuteToggles++;
  Serial.println(believedUnmuted[currentMode]
                     ? "Mute toggled: now unmuted (assumed)"
                     : "Mute toggled: now muted (assumed)");
}

// ---------- TOT ----------
void updateTOT() {
  if (buzzerUntilMs && millis() >= buzzerUntilMs) buzzerOff();
  if (!txActive || cfgTotSeconds == 0) return;
  uint32_t elapsedMs = millis() - txStartMs;
  uint32_t limitMs = cfgTotSeconds * 1000UL;
  if (elapsedMs >= limitMs) {
    txOff();  // unkey whatever the pedal says
    totLockedOut = true;
    totHits++;
    prefs.putUInt("tothits", totHits);
    buzzerBeep(700);
    Serial.println("TOT: time-out. Release pedal to reset.");
    return;
  }
  uint32_t remainMs = limitMs - elapsedMs;
  if (remainMs <= cfgWarnSeconds * 1000UL &&
      (totNextBeepMs == 0 || millis() >= totNextBeepMs)) {
    buzzerBeep(120);
    totNextBeepMs = millis() + (remainMs <= 5000 ? 1000 : 5000);
  }
}
bool totFlashing() {
  if (millis() < flashUntilMs) return true;
  if (totLockedOut && stablePressed) return true;
  if (txActive && cfgTotSeconds) {
    uint32_t remainMs = cfgTotSeconds * 1000UL - (millis() - txStartMs);
    if (remainMs <= 5000) return true;
  }
  return false;
}

// ---------- Menu ----------
const char *MENU_LABELS[] = {
  "Mode", "TOT", "Warn", "Buzzer", "Roger", "ID remind", "Key",
  "Callsign", "Show call", "SBT", "Pedal", "Flip SCN",
  "Stats", "Diagnostics", "Exit menu"
};
constexpr uint8_t MENU_COUNT = sizeof(MENU_LABELS) / sizeof(MENU_LABELS[0]);
enum MenuItem : uint8_t { MI_MODE, MI_TOT, MI_WARN, MI_BUZZER, MI_ROGER,
  MI_IDREMIND, MI_KEY, MI_CALLSIGN, MI_SHOWCALL, MI_SBT, MI_PEDAL,
  MI_FLIP, MI_STATS, MI_DIAG, MI_EXIT };
bool editingModeItem() {
  return screen == SCR_EDIT && menuCursor == MI_MODE;
}
const uint32_t TOT_PRESETS[] = {0, 30, 60, 90, 120, 180, 240, 300};
constexpr int TOT_PRESET_COUNT = sizeof(TOT_PRESETS) / sizeof(TOT_PRESETS[0]);

void applyMode(Mode m) {
  if (m == currentMode) return;
  releaseAllOutputs();
  if (stablePressed) ignoreCurrentPress = true;
  currentMode = m;
  prefs.putUChar("mode", static_cast<uint8_t>(currentMode));
  Serial.print("Mode: "); Serial.println(modeName());
}
void menuValue(uint8_t i, char *buf, size_t n) {
  switch (i) {
    case MI_MODE: snprintf(buf, n, "%s", modeName()); break;
    case MI_TOT:
      if (cfgTotSeconds) snprintf(buf, n, "%lus", (unsigned long)cfgTotSeconds);
      else snprintf(buf, n, "off");
      break;
    case MI_WARN: snprintf(buf, n, "%lus", (unsigned long)cfgWarnSeconds); break;
    case MI_BUZZER: snprintf(buf, n, "%s", cfgBuzzer ? "On" : "Off"); break;
    case MI_ROGER: snprintf(buf, n, "%s", cfgRoger ? "On" : "Off"); break;
    case MI_IDREMIND: snprintf(buf, n, "%s", cfgIdRemind ? "On" : "Off"); break;
    case MI_KEY: snprintf(buf, n, "%s", keyName()); break;
    case MI_CALLSIGN:
      snprintf(buf, n, "%s", cfgCallsign[0] ? cfgCallsign : "(none)");
      break;
    case MI_SHOWCALL: snprintf(buf, n, "%s", cfgShowCall ? "On" : "Off"); break;
    case MI_SBT:
      if (cfgSbtSeconds) snprintf(buf, n, "%lus", (unsigned long)cfgSbtSeconds);
      else snprintf(buf, n, "Off");
      break;
    case MI_PEDAL: snprintf(buf, n, "%s", cfgPedalInv ? "Inverted" : "Normal"); break;
    case MI_FLIP: snprintf(buf, n, "%s", cfgFlip ? "On" : "Off"); break;
    default: buf[0] = '\0'; break;
  }
}
// TOT presets clamp at both ends and never wrap: an extra
// detent must not land on TOT off. Custom serial values step
// to the next preset above/below.
void stepTotPreset(int dir) {
  int idx = -1;
  if (dir > 0) {
    for (int i = 0; i < TOT_PRESET_COUNT; i++)
      if (TOT_PRESETS[i] > cfgTotSeconds) { idx = i; break; }
  } else {
    for (int i = TOT_PRESET_COUNT - 1; i >= 0; i--)
      if (TOT_PRESETS[i] < cfgTotSeconds) { idx = i; break; }
  }
  if (idx >= 0) {
    cfgTotSeconds = TOT_PRESETS[idx];
    if (cfgTotSeconds && cfgWarnSeconds > cfgTotSeconds)
      cfgWarnSeconds = cfgTotSeconds;
    settingsDirty = true;
  }
}
void editTurn(int dir) {
  switch (menuCursor) {
    case MI_MODE:
      applyMode(static_cast<Mode>((currentMode + dir + 4) % 4));
      break;
    case MI_TOT: stepTotPreset(dir); break;
    case MI_WARN: {
      int w = (int)cfgWarnSeconds + dir * 5;
      cfgWarnSeconds = w < 0 ? 0 : (w > 60 ? 60 : w);
      settingsDirty = true;
      break;
    }
    case MI_BUZZER: cfgBuzzer = !cfgBuzzer; settingsDirty = true; break;
    case MI_ROGER: cfgRoger = !cfgRoger; settingsDirty = true; break;
    case MI_IDREMIND:
      cfgIdRemind = !cfgIdRemind;
      idActive = false; txSinceId = 0;  // countdown starts at first TX
      settingsDirty = true;
      break;
    case MI_KEY: {
      // F13..F24 then Space, wrapping both ways.
      int idx = (cfgPttKey == 0x2C) ? 12 : (cfgPttKey - 0x68);
      idx = (idx + dir + 13) % 13;
      if (stablePressed) {  // never leave the old key stuck down
        releaseAllOutputs();
        ignoreCurrentPress = true;
      }
      cfgPttKey = (idx == 12) ? 0x2C : (0x68 + idx);
      settingsDirty = true;
      break;
    }
    case MI_SHOWCALL: cfgShowCall = !cfgShowCall; settingsDirty = true; break;
    case MI_SBT: {
      static const uint32_t opts[3] = {0, 30, 60};
      int idx = cfgSbtSeconds == 0 ? 0 : (cfgSbtSeconds == 30 ? 1 : 2);
      idx += dir;
      if (idx < 0) idx = 0;
      if (idx > 2) idx = 2;
      cfgSbtSeconds = opts[idx];
      settingsDirty = true;
      break;
    }
    case MI_PEDAL:
      cfgPedalInv = !cfgPedalInv;
      resyncPedalAfterPolarityChange();
      settingsDirty = true;
      break;
    default: break;
  }
}

// Callsign editor: 6 chars, turn cycles space A-Z 0-9 /,
// click advances, long-press finishes early.
const char CALL_CHARS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/";
uint8_t callPos = 0;
char callEdit[7] = "      ";
void startCallsignEdit() {
  for (int i = 0; i < 6; i++)
    callEdit[i] = cfgCallsign[i] ? cfgCallsign[i] : ' ';
  callEdit[6] = '\0';
  callPos = 0;
  screen = SCR_CALLSIGN;
}
void finishCallsignEdit() {
  int len = 6;
  while (len > 0 && callEdit[len - 1] == ' ') len--;
  memcpy(cfgCallsign, callEdit, len);
  cfgCallsign[len] = '\0';
  saveSettings();
  screen = SCR_MENU;
  Serial.print("Callsign: ");
  Serial.println(cfgCallsign[0] ? cfgCallsign : "(none)");
}

void applyFlip() {
#if DISPLAY_ENABLED
  if (displayOk && display) display->setRotation(cfgFlip ? 2 : 0);
#endif
}

// (Re)construct the display at a height and probe both
// addresses. Used at boot and to preview the size choice
// during first-boot config.
bool initDisplay(uint8_t height) {
#if DISPLAY_ENABLED
  delete display;
  display = new Adafruit_SSD1306(128, height, &Wire, -1);
  displayOk = false;
  for (uint8_t addr : OLED_ADDRS) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0 &&
        display->begin(SSD1306_SWITCHCAPVCC, addr)) {
      oledAddr = addr;
      displayOk = true;
      break;
    }
  }
  if (displayOk) {
    applyFlip();
    display->clearDisplay();
    display->display();
  }
  return displayOk;
#else
  (void)height;
  return false;
#endif
}
void startFirstBoot() {
  fbStage = FB_SIZE;
  fbSel = (cfgDispH == 32) ? 1 : 0;
  screen = SCR_HOME;
  menuLocked = false;
  dispBlank = false;
  activity();
  initDisplay(fbSel ? 32 : 64);  // preview at chosen size
  Serial.println("First-boot setup: pick display size");
}

// ---------- Encoder input events ----------
// Turn/click/long/triple-click, wake-only when blanked,
// ignored while the pedal is down.
uint32_t clickTimes[3] = {0, 0, 0};
void onTurn(int dir) {
  encValue += dir;
  if (encValue > 999) encValue = 999;
  if (encValue < -999) encValue = -999;
  if (dispBlank) { activity(); return; }
  activity();
  if (fbStage == FB_SIZE) {
    fbSel = (fbSel + dir + 2) % 2;
    initDisplay(fbSel ? 32 : 64);  // live preview
    return;
  }
  if (fbStage == FB_ASK) {
    fbSel = (fbSel + dir + 2) % 2;
    return;
  }
  if ((stablePressed && !ignoreCurrentPress) || menuLocked ||
      cfgPedalLocked) return;
  if (screen == SCR_MENU || screen == SCR_EDIT) {
    railBlinkDir = dir;
    railBlinkUntilMs = millis() + 150;
  }
  if (screen == SCR_MENU)
    menuCursor = (menuCursor + dir + MENU_COUNT) % MENU_COUNT;
  else if (screen == SCR_EDIT)
    editTurn(dir);
  else if (screen == SCR_CALLSIGN) {
    const char *p = strchr(CALL_CHARS, callEdit[callPos]);
    int idx = p ? (p - CALL_CHARS) : 0;
    int n = sizeof(CALL_CHARS) - 1;
    callEdit[callPos] = CALL_CHARS[(idx + dir + n) % n];
  }
}
void onClick() {
  if (dispBlank) { activity(); return; }  // wake only, no menu
  activity();
  if (fbStage == FB_SIZE) {
    cfgDispH = fbSel ? 32 : 64;
    saveSettings();
    fbStage = FB_ASK;
    fbSel = 1;  // No pre-selected
    Serial.print("Display size saved: 128x");
    Serial.println(cfgDispH);
    return;
  }
  if (fbStage == FB_ASK) {
    cfgSetupDone = true;
    saveSettings();
    bool wantSetup = (fbSel == 0);
    fbStage = FB_NONE;
    menuCursor = 0;
    screen = wantSetup ? SCR_MENU : SCR_HOME;
    Serial.println(wantSetup ? "Opening settings menu"
                             : "Skipping setup, going home");
    return;
  }
  if (stablePressed && !ignoreCurrentPress) return;
  uint32_t now = millis();
  clickTimes[0] = clickTimes[1];
  clickTimes[1] = clickTimes[2];
  clickTimes[2] = now;
  if (clickTimes[0] && now - clickTimes[0] < 900) {
    clickTimes[0] = clickTimes[1] = clickTimes[2] = 0;
    if (!cfgPedalLocked) {
      menuLocked = !menuLocked;
      screen = SCR_HOME;
      Serial.println(menuLocked ? "Menu locked" : "Menu unlocked");
    }
    return;
  }
  if (cfgPedalLocked || menuLocked) return;
  switch (screen) {
    case SCR_HOME: screen = SCR_MENU; break;
    case SCR_STATS:
    case SCR_DIAG: screen = SCR_MENU; break;
    case SCR_CALLSIGN:
      if (++callPos >= 6) finishCallsignEdit();
      break;
    case SCR_EDIT:
      screen = SCR_MENU;
      if (settingsDirty) saveSettings();
      break;
    case SCR_MENU:
      switch (menuCursor) {
        case MI_EXIT: screen = SCR_HOME; break;
        case MI_CALLSIGN: startCallsignEdit(); break;
        case MI_STATS: screen = SCR_STATS; break;
        case MI_DIAG: screen = SCR_DIAG; break;
        case MI_FLIP:
          cfgFlip = !cfgFlip;
          applyFlip();
          saveSettings();
          break;
        default: screen = SCR_EDIT; break;
      }
      break;
  }
}
void onLongPress() {
  if (dispBlank) { activity(); return; }
  activity();
  if (fbStage != FB_NONE) return;
  if (stablePressed) return;
  if (cfgPedalLocked) {
    cfgPedalLocked = false;
    saveSettings();
    Serial.println("Pedal unlocked");
    return;
  }
  if (menuLocked) return;
  switch (screen) {
    case SCR_HOME:
      cfgPedalLocked = true;
      saveSettings();
      Serial.println("Pedal locked");
      break;
    case SCR_STATS:
      statTx = 0; statMuteToggles = 0; statAirtimeMs = 0;
      statLongestMs = 0; lastTxMs = 0; bootMs = millis();
      Serial.println("Stats reset");
      break;
    case SCR_CALLSIGN: finishCallsignEdit(); break;
    default:
      if (settingsDirty) saveSettings();
      screen = SCR_HOME;
      break;
  }
}
void updateEncoder() {
  static uint8_t lastState = 0;
  static int accum = 0;
  static bool started = false;
  static bool swStable = false, swLast = false, longFired = false;
  static uint32_t swChangeMs = 0, swDownMs = 0;
  uint8_t state = (digitalRead(ENC_A_PIN) == LOW ? 2 : 0) |
                  (digitalRead(ENC_B_PIN) == LOW ? 1 : 0);
  if (!started) { lastState = state; started = true; }
  static const int8_t table[16] = {0,-1,1,0, 1,0,0,-1,
                                   -1,0,0,1, 0,1,-1,0};
  accum += table[(lastState << 2) | state];
  lastState = state;
  if (accum >= 4) { accum = 0; onTurn(+1); }
  else if (accum <= -4) { accum = 0; onTurn(-1); }
  bool sw = (digitalRead(ENC_SW_PIN) == LOW);
  if (sw != swLast) { swLast = sw; swChangeMs = millis(); }
  if (millis() - swChangeMs >= DEBOUNCE_MS && swStable != swLast) {
    swStable = swLast;
    if (swStable) {
      swDownMs = millis();
      longFired = false;
    } else if (!longFired) {
      onClick();
    }
  }
  if (swStable && !longFired && millis() - swDownMs >= LONG_PRESS_MS) {
    longFired = true;
    onLongPress();
  }
}

// ---------- Display ----------
static const unsigned char iconFT[] PROGMEM = {
  0x00,0x00,0x00, 0x7F,0xFF,0xFE, 0x40,0x00,0x02, 0x40,0x00,0x02,
  0x5F,0xFF,0xFA, 0x50,0x00,0x0A, 0x50,0x00,0x0A, 0x48,0x00,0x12,
  0x48,0x00,0x12, 0x44,0x00,0x22, 0x44,0x00,0x22, 0x42,0x00,0x42,
  0x21,0x00,0x84, 0x21,0x00,0x84, 0x10,0x81,0x08, 0x08,0x81,0x10,
  0x04,0x81,0x20, 0x02,0x81,0x40, 0x01,0x81,0x80, 0x00,0xFF,0x00,
  0x00,0x81,0x00, 0x00,0x81,0x00, 0x01,0xFF,0x80, 0x03,0xFF,0xC0
};
#if DISPLAY_ENABLED
void drawCentered(const char *s, int y, uint8_t size) {
  display->setTextSize(size);
  int w = (int)strlen(s) * 6 * size;
  display->setCursor((128 - w) / 2, y);
  display->print(s);
}
void fmtClock(uint32_t sec, char *buf, size_t n) {
  snprintf(buf, n, "%lu:%02lu", (unsigned long)(sec / 60),
           (unsigned long)(sec % 60));
}
void renderDisplay() {
  if (!displayOk) return;
  bool invert = totFlashing() && ((millis() / 250) % 2 == 0);
  display->invertDisplay(invert);
  display->clearDisplay();
  display->setTextWrap(false);  // 21 chars/line at size 1; never wrap
  display->setTextColor(SSD1306_WHITE);
  display->setTextSize(1);
  display->setFont(nullptr);  // classic font unless menu/32
  const int H = display->height();
  char line[40], val[24];
  if (dispBlank) { display->display(); return; }

  if (fbStage != FB_NONE) {
    // Rendered in the top 32 rows so both sizes can see it.
    auto drawOption = [&](const char *label, int x, int y, bool sel) {
      char buf[16];
      snprintf(buf, sizeof(buf), "<%s>", label);
      if (sel) {
        display->fillRect(x - 2, y - 1, (int)strlen(buf) * 6 + 4, 10,
                          SSD1306_WHITE);
        display->setTextColor(SSD1306_BLACK);
      }
      display->setCursor(x, y);
      display->print(buf);
      display->setTextColor(SSD1306_WHITE);
    };
    if (fbStage == FB_SIZE) {
      display->setCursor(0, 2);
      display->print("Display size?");
      drawOption("128x64", 4, 14, fbSel == 0);
      drawOption("128x32", 68, 14, fbSel == 1);
      display->setCursor(0, 24);
      display->print("turn=pick click=ok");
    } else {
      display->setCursor(0, 2);
      display->print("Set up device?");
      drawOption("Yes", 16, 14, fbSel == 0);
      drawOption("No", 76, 14, fbSel == 1);
      display->setCursor(0, 24);
      display->print(H > 32 ? "Yes opens settings menu"
                            : "Yes = settings");
    }
    display->display();
    return;
  }

  if (cfgPedalLocked && !stablePressed) {
    drawCentered("Pedal Locked", H / 2 - 14, 1);
    drawCentered("Long-press to unlock", H / 2 + 2, 1);
  } else if (menuLocked && !stablePressed) {
    drawCentered("Menu Locked", H / 2 - 14, 1);
    drawCentered("Triple-click unlock", H / 2 + 2, 1);
  } else if (stablePressed && ignoreCurrentPress &&
             screen == SCR_HOME) {
    display->setCursor(0, 2);
    display->print("Menu exited");
    display->setCursor(0, 14);
    display->print("Release pedal");
    if (H > 32) {
      display->setCursor(0, 26);
      display->print("to re-arm. Nothing");
      display->setCursor(0, 38);
      display->print("was transmitted.");
    }
  } else if (totLockedOut && stablePressed) {
    if (H > 32) display->drawBitmap(52, 0, iconFT, 24, 24, SSD1306_WHITE);
    drawCentered("Your time is up", H > 32 ? 28 : 2, H > 32 ? 2 : 1);
    drawCentered("Unkey", H > 32 ? 46 : 16, H > 32 ? 2 : 1);
  } else if (stablePressed && !ignoreCurrentPress) {
    // Microphone Active banner, inverted.
    int bh = H > 32 ? 34 : 14;
    display->fillRect(0, 0, 128, bh, SSD1306_WHITE);
    display->setTextColor(SSD1306_BLACK);
    if (H > 32) {
      drawCentered("Microphone", 2, 2);
      drawCentered("Active", 18, 2);
    } else {
      drawCentered("Microphone Active", 3, 1);
    }
    display->setTextColor(SSD1306_WHITE);
    int y = bh + (H > 32 ? 4 : 3);
    if (isTxMode() && cfgTotSeconds) {
      uint32_t remainMs = cfgTotSeconds * 1000UL - (millis() - txStartMs);
      // Short mode name: the full one plus UNKEY exceeds 21 chars.
      snprintf(line, sizeof(line), "%s TOT %lus%s",
               currentMode == MODE_RADIO_PTT ? "Radio" : keyName(),
               (unsigned long)((remainMs + 999) / 1000),
               remainMs <= cfgWarnSeconds * 1000UL ? " UNKEY" : "");
      display->setCursor(0, y);
      display->print(line);
      int pct = 100 - (int)(remainMs * 100 / (cfgTotSeconds * 1000UL));
      int barY = H > 32 ? y + 10 : 26;
      int barH = H > 32 ? 7 : 5;
      display->drawRect(0, barY, 128, barH, SSD1306_WHITE);
      display->fillRect(0, barY, 128 * pct / 100, barH, SSD1306_WHITE);
    } else if (isTxMode()) {
      snprintf(line, sizeof(line), "%s TX %lus", modeName(),
               (unsigned long)((millis() - txStartMs) / 1000));
      display->setCursor(0, y);
      display->print(line);
    } else {
      display->setCursor(0, y);
      display->print(modeName());
    }
  } else if (screen == SCR_HOME) {
    if (cfgShowCall && cfgCallsign[0])
      snprintf(line, sizeof(line), "Foot Switch PTT-%s", cfgCallsign);
    else
      snprintf(line, sizeof(line), "Foot Switch PTT");
    display->setCursor(0, 0);
    display->print(line);
    if (isTxMode() && lastTxMs) {
      // Last TX stays right of the mode; "Mode:" is dropped and
      // long mode names shortened so the line fits 21 chars.
      const char *shortMode = modeName();
      if (currentMode == MODE_KEY_HOLD && cfgPttKey == 0x2C)
        shortMode = "Space";
      else if (currentMode == MODE_RADIO_PTT && lastTxMs >= 100000)
        shortMode = "Radio";
      else if (currentMode == MODE_KEY_HOLD && lastTxMs >= 1000000)
        shortMode = keyName();
      snprintf(line, sizeof(line), "%s Last TX:%lus", shortMode,
               (unsigned long)(lastTxMs / 1000));
    } else
      snprintf(line, sizeof(line), "Mode: %s", modeName());
    display->setCursor(0, H > 32 ? 14 : 9);
    display->print(line);
    snprintf(line, sizeof(line), "Roger %s | Buzzer %s",
             cfgRoger ? "On" : "Off", cfgBuzzer ? "On" : "Off");
    display->setCursor(0, H > 32 ? 26 : 17);
    display->print(line);
    if (cfgIdRemind && idActive) {
      char clk[12];
      uint32_t idSec = (idDueMs - millis()) / 1000;
      fmtClock(idSec, clk, sizeof(clk));
      if (idSec >= 600)
        snprintf(line, sizeof(line), "ID %s | click=menu", clk);
      else
        snprintf(line, sizeof(line), "ID in %s click=menu", clk);
    } else if (cfgIdRemind) {
      snprintf(line, sizeof(line), "ID on | click=menu");
    } else if (cfgTotSeconds) {
      snprintf(line, sizeof(line), "TOT %lus click=menu",
               (unsigned long)cfgTotSeconds);
    } else {
      snprintf(line, sizeof(line), "TOT off click=menu");
    }
    display->setCursor(0, H > 32 ? 38 : 25);
    display->print(line);
  } else if (screen == SCR_STATS) {
    uint32_t duty = statAirtimeMs * 100 /
                    (millis() - bootMs > 0 ? millis() - bootMs : 1);
    char clk[12];
    fmtClock((uint32_t)(statAirtimeMs / 1000), clk, sizeof(clk));
    display->setCursor(0, 0);
    display->print("Session Stats");
    snprintf(line, sizeof(line), "Transmissions: %lu",
             (unsigned long)statTx);
    display->setCursor(0, 11); display->print(line);
    snprintf(line, sizeof(line), "Airtime %s Duty%lu%%", clk,
             (unsigned long)duty);
    if (strlen(line) > 21)
      snprintf(line, sizeof(line), "Air %s Duty%lu%%", clk,
               (unsigned long)duty);
    display->setCursor(0, 20); display->print(line);
    if (H > 32) {
      snprintf(line, sizeof(line), "Longest:%lus Mutes:%lu",
               (unsigned long)(statLongestMs / 1000),
               (unsigned long)statMuteToggles);
      if (strlen(line) > 21)
        snprintf(line, sizeof(line), "Long:%lus Mutes:%lu",
                 (unsigned long)(statLongestMs / 1000),
                 (unsigned long)statMuteToggles);
      display->setCursor(0, 29); display->print(line);
      snprintf(line, sizeof(line), "TOT hits: %lu",
               (unsigned long)totHits);
      display->setCursor(0, 38); display->print(line);
      if (totHits >= 1)
        display->drawBitmap(88, 34, iconFT, 24, 24, SSD1306_WHITE);
      display->setCursor(0, 54);
      display->print("long-press = reset");
    } else {
      snprintf(line, sizeof(line), "TOT hits: %lu Long: %lus",
               (unsigned long)totHits,
               (unsigned long)(statLongestMs / 1000));
      display->setCursor(0, 29); display->print(line);
    }
  } else if (screen == SCR_DIAG) {
    display->setCursor(0, 0);
    display->print("Diagnostics");
    snprintf(line, sizeof(line), "Pedal: %s (%s)",
             readPedal() ? "DOWN" : "up", cfgPedalInv ? "inv" : "norm");
    display->setCursor(0, 11); display->print(line);
    snprintf(line, sizeof(line), "Encode Value Test%+ld",
             (long)encValue);
    display->setCursor(0, 20); display->print(line);
    if (H > 32) {
      snprintf(line, sizeof(line), "Display I2C: 0x%02X 128x%d", oledAddr, H);
      display->setCursor(0, 29); display->print(line);
      display->setCursor(0, 38);
      display->print("Firmware: Full v1.0");
    }
  } else if (screen == SCR_CALLSIGN) {
    if (H > 32) {
      display->setCursor(0, 0);
      display->print("Callsign turn=letter");
    }
    display->setTextSize(2);
    for (int i = 0; i < 6; i++) {
      int x = 16 + i * 16, y = H > 32 ? 18 : 6;
      if (i == callPos) display->fillRect(x - 2, y - 2, 16, 20, SSD1306_WHITE);
      display->setTextColor(i == callPos ? SSD1306_BLACK : SSD1306_WHITE);
      display->setCursor(x, y);
      display->print(callEdit[i] == ' ' ? '_' : callEdit[i]);
    }
    display->setTextColor(SSD1306_WHITE);
    display->setTextSize(1);
    if (H > 32) {
      display->setCursor(0, 48);
      display->print("click=next  long=done");
    }
  } else {  // menu / edit
    // 128x64: classic font, 4 rows. 128x32: TomThumb
    // small font, 3 rows. Right rail on both: up triangle
    // below the header line, vertical bar, down triangle;
    // turning blinks that direction's triangle for 150ms.
    bool small = (H <= 32);
    int rows = small ? 3 : 4;
    int top = small ? 2 : 13;
    if (!small) {
      display->setCursor(0, 0);
      display->print(screen == SCR_EDIT ? "Edit turn click=done"
                                        : "Settings (click=edit)");
      display->drawLine(0, 10, 119, 10, SSD1306_WHITE);
    } else {
      display->setFont(&TomThumb);
    }
    int startRow = (int)menuCursor - 1;
    if (startRow < 0) startRow = 0;
    if (startRow > (int)MENU_COUNT - rows) startRow = MENU_COUNT - rows;
    for (int r = 0; r < rows; r++) {
      int i = startRow + r;
      bool sel = (i == menuCursor);
      menuValue(i, val, sizeof(val));
      char shown[28];
      if (sel && screen == SCR_EDIT && val[0])
        snprintf(shown, sizeof(shown), "<%s>", val);
      else
        snprintf(shown, sizeof(shown), "%s", val);
      if (small) {
        int y = 8 + r * 10;  // TomThumb baseline
        display->setCursor(0, y);
        display->print(sel ? ">" : " ");
        display->setCursor(6, y);
        display->print(MENU_LABELS[i]);
        if (shown[0]) {
          int16_t bx, by; uint16_t bw, bh;
          display->getTextBounds(shown, 0, 0, &bx, &by, &bw, &bh);
          int vx = 62;
          int maxVx = 117 - (int)bw;
          if (vx > maxVx) vx = maxVx;
          if (sel) {
            display->fillRect(vx - 2, y - 6, bw + 4, 8, SSD1306_WHITE);
            display->setTextColor(SSD1306_BLACK);
          }
          display->setCursor(vx, y);
          display->print(shown);
          display->setTextColor(SSD1306_WHITE);
        }
      } else {
        int y = top + r * 12;
        display->setCursor(0, y);
        display->print(sel ? ">" : " ");
        display->setCursor(8, y);
        display->print(MENU_LABELS[i]);
        if (shown[0]) {
          int vx = 62;
          int maxVx = 117 - (int)strlen(shown) * 6;
          if (vx > maxVx) vx = maxVx;
          if (sel) {
            display->fillRect(vx - 2, y - 1,
                              (int)strlen(shown) * 6 + 4, 10,
                              SSD1306_WHITE);
            display->setTextColor(SSD1306_BLACK);
          }
          display->setCursor(vx, y);
          display->print(shown);
          display->setTextColor(SSD1306_WHITE);
        }
      }
    }
    display->setFont(nullptr);
    // Right rail: triangles + bar, x 120..127.
    int upY = small ? 1 : 12;  // below the Settings line
    int downY = H - 7;
    bool blink = millis() < railBlinkUntilMs;
    if (blink && railBlinkDir < 0)
      display->fillRect(119, upY - 1, 9, 8, SSD1306_WHITE);
    display->fillTriangle(124, upY, 120, upY + 6, 127, upY + 6,
                          (blink && railBlinkDir < 0)
                              ? SSD1306_BLACK : SSD1306_WHITE);
    display->fillRect(122, upY + 8, 4, downY - (upY + 8) - 1,
                      SSD1306_WHITE);
    if (blink && railBlinkDir > 0)
      display->fillRect(119, downY - 1, 9, 8, SSD1306_WHITE);
    display->fillTriangle(124, H - 1, 120, downY, 127, downY,
                          (blink && railBlinkDir > 0)
                              ? SSD1306_BLACK : SSD1306_WHITE);
  }
  display->display();
}
#else
void renderDisplay() {}
#endif

void updateBlanking() {
  if (fbStage != FB_NONE) return;
  // Screen stays awake while an ID countdown is running:
  // a countdown you cannot see is not a countdown.
  bool idCounting = cfgIdRemind && idActive;
  if (cfgSbtSeconds && !idCounting && !dispBlank && !stablePressed &&
      millis() - lastActivityMs > cfgSbtSeconds * 1000UL) {
    dispBlank = true;
    blankSinceMs = millis();
    cursorReverted = false;
    screen = SCR_HOME;
    if (settingsDirty) saveSettings();
  }
  if (dispBlank && !cursorReverted &&
      millis() - blankSinceMs > 30000) {
    menuCursor = 0;
    cursorReverted = true;
  }
}

// ---------- Morse callsign flash (onboard LED) ----------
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
  if (stablePressed) {  // pedal cancels; keep red TX LED
    morsePattern = "";
    if (txActive) rgbLedWrite(RGB_BUILTIN, 40, 0, 0);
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
  if (morseIdx >= morsePattern.length()) { morsePattern = ""; return; }
  char c = morsePattern[morseIdx];
  if (c == ' ') { morseIdx++; morseNextMs = millis() + DOT * 2; return; }
  rgbLedWrite(RGB_BUILTIN, 0, 30, 30);
  morseOn = true;
  morseNextMs = millis() + (c == '-' ? DOT * 3 : DOT);
}

// ---------- Serial configuration ----------
// Strict parsers: a typo must never silently change a
// setting -- in particular `tot abc` must not disable TOT.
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
void showSettings() {
  Serial.println("--- settings (saved to flash) ---");
  Serial.print("mode "); Serial.println(modeName());
  Serial.print("tot ");
  Serial.println(cfgTotSeconds ? String(cfgTotSeconds) + "s" : "off");
  Serial.print("warn "); Serial.print(cfgWarnSeconds); Serial.println("s");
  Serial.print("buzzer "); Serial.println(cfgBuzzer ? "on" : "off");
  Serial.print("roger "); Serial.println(cfgRoger ? "on" : "off");
  Serial.print("idremind "); Serial.print(cfgIdRemind ? "on " : "off ");
  Serial.print(cfgIdMinutes); Serial.println("min");
  Serial.print("key "); Serial.println(keyName());
  Serial.print("id "); Serial.println(cfgCallsign[0] ? cfgCallsign : "(none)");
  Serial.print("showcall "); Serial.println(cfgShowCall ? "on" : "off");
  Serial.print("sbt ");
  Serial.println(cfgSbtSeconds ? String(cfgSbtSeconds) + "s" : "off");
  Serial.print("flip "); Serial.println(cfgFlip ? "on" : "off");
  Serial.print("pedal "); Serial.println(cfgPedalInv ? "inverted" : "normal");
  Serial.print("pedal lock "); Serial.println(cfgPedalLocked ? "on" : "off");
  Serial.print("display 128x"); Serial.print(cfgDispH);
  Serial.println(cfgSetupDone ? " (setup done)" : " (setup pending)");
}
void releaseBeforeKeyChange() {
  if (stablePressed) {
    releaseAllOutputs();
    ignoreCurrentPress = true;
  }
}
void handleCommand(String line) {
  line.trim();
  if (!line.length()) return;
  String cmd = line, arg = "";
  int sp = line.indexOf(' ');
  if (sp > 0) {
    cmd = line.substring(0, sp);
    arg = line.substring(sp + 1);
    arg.trim();
  }
  cmd.toLowerCase();
  uint32_t v;
  bool b;
  if (cmd == "help") {
    Serial.println("Commands: show | tot <sec|off> | warn <sec> | buzzer on/off");
    Serial.println("roger on/off | idremind on/off | idmin <min>");
    Serial.println("key f13..f24|space | id <callsign, max 6> | morse");
    Serial.println("showcall on/off | sbt off|30|60 | flip on/off");
    Serial.println("pedal normal|inverted | setup | reset");
    return;
  } else if (cmd == "show") {
    showSettings(); return;
  } else if (cmd == "tot") {
    if (arg == "off" || arg == "0") cfgTotSeconds = 0;
    else if (parseUintArg(arg, 3, 3600, v)) cfgTotSeconds = v;
    else { Serial.println("tot must be off or 3..3600 seconds; unchanged"); return; }
    if (cfgTotSeconds && cfgWarnSeconds > cfgTotSeconds)
      cfgWarnSeconds = cfgTotSeconds;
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
    idActive = false; txSinceId = 0;
  } else if (cmd == "idmin") {
    if (!parseUintArg(arg, 1, 120, v)) {
      Serial.println("idmin must be 1..120 minutes; unchanged"); return;
    }
    cfgIdMinutes = v;
  } else if (cmd == "key") {
    arg.toLowerCase();
    if (arg == "space") {
      releaseBeforeKeyChange();
      cfgPttKey = 0x2C;
    } else if (arg.length() >= 2 && arg[0] == 'f' &&
               parseUintArg(arg.substring(1), 13, 24, v)) {
      releaseBeforeKeyChange();
      cfgPttKey = 0x68 + (v - 13);
    } else {
      Serial.println("key must be f13..f24 or space; unchanged"); return;
    }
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
  } else if (cmd == "showcall") {
    if (!parseOnOff(arg, b)) { Serial.println("showcall on/off only; unchanged"); return; }
    cfgShowCall = b;
  } else if (cmd == "sbt") {
    if (arg == "off" || arg == "0") cfgSbtSeconds = 0;
    else if (arg == "30") cfgSbtSeconds = 30;
    else if (arg == "60") cfgSbtSeconds = 60;
    else { Serial.println("sbt must be off, 30 or 60; unchanged"); return; }
  } else if (cmd == "flip") {
    if (!parseOnOff(arg, b)) { Serial.println("flip on/off only; unchanged"); return; }
    cfgFlip = b;
    applyFlip();
  } else if (cmd == "pedal") {
    arg.toLowerCase();
    if (arg == "normal") cfgPedalInv = false;
    else if (arg == "inverted") cfgPedalInv = true;
    else { Serial.println("pedal normal|inverted only; unchanged"); return; }
    resyncPedalAfterPolarityChange();
  } else if (cmd == "setup") {
    // Re-run first-boot questions immediately (display
    // size, then set-up-or-not). Without a display, they
    // run on the next boot that has one.
    cfgSetupDone = false;
    saveSettings();
    releaseBeforeKeyChange();
#if DISPLAY_ENABLED
    if (displayOk) {
      startFirstBoot();
      Serial.println("First-boot setup restarted");
      return;
    }
#endif
    Serial.println("Setup will run at next boot with a display");
    return;
  } else if (cmd == "reset") {
    releaseBeforeKeyChange();
    cfgTotSeconds = 120; cfgWarnSeconds = 15; cfgIdMinutes = 10;
    cfgBuzzer = true; cfgRoger = false; cfgIdRemind = false;
    cfgShowCall = false; cfgFlip = false; cfgPedalInv = false;
    cfgSbtSeconds = 30; cfgPttKey = 0x68; cfgCallsign[0] = '\0';
    cfgPedalLocked = false;
    cfgDispH = 64;
    cfgSetupDone = false;  // first-boot questions return
    idActive = false; txSinceId = 0;
    applyFlip();
  } else {
    Serial.println("Unknown command, type help"); return;
  }
  saveSettings();
  showSettings();
  if (cmd == "reset") {
#if DISPLAY_ENABLED
    if (displayOk) startFirstBoot();
#endif
  }
}
void updateSerial() {
  static String buf = "";
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { handleCommand(buf); buf = ""; }
    else if (buf.length() < 40) buf += c;
  }
}

// ---------- Setup / loop ----------
void setup() {
  pinMode(FOOT_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(OPTO_PIN, OUTPUT);
  digitalWrite(OPTO_PIN, LOW);
  pinMode(ENC_A_PIN, INPUT_PULLUP);
  pinMode(ENC_B_PIN, INPUT_PULLUP);
  pinMode(ENC_SW_PIN, INPUT_PULLUP);
  buzzerOff();
  Serial.begin(115200);

  prefs.begin("footptt", false);
  loadSettings();

#if DISPLAY_ENABLED
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);
  if (!cfgSetupDone) {
    // First boot: preview at the saved/default size, then
    // ask. No display found: stay pending for a later boot.
    if (initDisplay(cfgDispH)) {
      startFirstBoot();
    } else {
      Serial.println("SSD1306 not found at 0x3C or 0x3D; serial/menu still run.");
      Serial.println("First-boot setup pending until a display is fitted.");
    }
  } else if (!initDisplay(cfgDispH)) {
    Serial.println("SSD1306 not found at 0x3C or 0x3D; serial/menu still run.");
  }
#endif

  USB.manufacturerName("DIY");
  USB.productName("Foot Switch PTT");
  USB.serialNumber("FOOTPTT001");
  Keyboard.begin();
  USB.begin();
  Keyboard.releaseAll();

  bootMs = millis();
  lastActivityMs = millis();
  // Boot-held pedal: swallow until released and pressed again.
  lastReading = readPedal();
  lastChangeMs = millis();
  stablePressed = lastReading;
  if (stablePressed) ignoreCurrentPress = true;

  Serial.print("Foot Switch PTT Full (display) ready. Mode: ");
  Serial.println(modeName());
  Serial.println("Type help for settings.");
  if (cfgCallsign[0]) startMorse();
}

void loop() {
  updateEncoder();
  bool reading = readPedal();
  if (reading != lastReading) {
    lastReading = reading;
    lastChangeMs = millis();
  }
  if (millis() - lastChangeMs >= DEBOUNCE_MS &&
      stablePressed != lastReading) {
    stablePressed = lastReading;
    if (stablePressed) onPedalDown(); else onPedalUp();
  }
  if (!isTxMode() && stablePressed && !ignoreCurrentPress &&
      !resyncDone && millis() - pressedSinceMs >= RESYNC_HOLD_MS) {
    resyncDone = true;
    believedUnmuted[currentMode] = !believedUnmuted[currentMode];
    Serial.println("Mute indication resynced (nothing sent)");
  }
  updateTOT();
  updateIdReminder();
  updateMorse();
  updateSerial();
  updateBlanking();
  static uint32_t lastRenderMs = 0;
  if (millis() - lastRenderMs >= 50) {
    lastRenderMs = millis();
    renderDisplay();
  }
  delay(1);
}
