# ESP32-S3 PTT Foot Switch - Designed for applications supporting custom keybinds for Push-To-Talk (PTT) activation.

A simple, USB-powered foot switch interface utilizes a <a href="https://www.amazon.com/s?k=esp32+s3">Generic ESP32-S3 SuperMini</a> combined with a budget-friendly <a href="https://www.amazon.com/REDGOOSE-Momentary-Switch-250VAC-1NO1NC/dp/B0BVB7PV35/">Momentary foot switch pedal</a>, costing roughly $10 in total.
Utilizing `HIDkeyboard.io` and the ESP32-S3's USB-OTG (TinyUSB) it emulates the a key while a momentary footswitch is held down.


**Features**
---
Versions: v1 `esp32-s3_foot_switch_ptt_v1.ino` · v2 `esp32-s3_foot_switch_ptt_v2.ino` ·
v3 `esp32-s3_foot_switch_ptt_v3.ino` (SP3T selector) ·
v4 `esp32-s3_foot_switch_ptt_v4.ino` (3 momentary buttons) ·
v5 `esp32-s3_foot_switch_ptt_v5.ino` (1 button + RGB LED) ·
v5.1 `esp32-s3_foot_switch_ptt_v5_1.ino` (1 button + 3 labeled LEDs)

| Feature | Versions | Notes |
|---|---|---|
| USB product name "Foot Switch PTT" + serial FOOTPTT001 | v1–v5.1 | Windows generic HID name. |
| Pedal debounce (25 ms) | v1–v5.1 | Buttons/selector debounced too (25 ms buttons, 50 ms selector). |
| Normally-open / normally-closed pedal toggle | v1–v5.1 | `SWITCH_ACTIVE_LOW` one-line change. |
| Serial debug output (115200) | v1–v5.1 | Press/release and mode-change messages. |
| Compile-time USB-mode check | v1–v5.1 | Errors clearly if Arduino USB Mode is not USB-OTG (TinyUSB). |
| Hold pedal = F13 down (push-to-talk) | v1–v5.1 | Core. Pedal on GPIO4, tip to GPIO4, sleeve to GND. |
| Onboard RGB LED: red while pressed/unmuted | v1–v5.1 | GPIO48. In tap modes red = believed unmuted (sketch cannot read the app's real mute state). |
| Mode chosen by editing one line + re-upload | v2 | `MODE` constant. v1 is F13-only; v3+ select in hardware/software. |
| Tap pedal = Ctrl+Shift+M mute toggle | v2–v5.1 | Teams/Discord default. Acts on pedal release. |
| Tap pedal = Alt+A mute toggle | v2–v5.1 | Zoom default. Acts on pedal release. |
| 2s pedal hold resyncs believed-mute LED | v2–v5.1 | Tap modes only; flips LED without sending anything. Each tap mode remembers its own believed state (RAM only). |
| SP3T on/on/on selector switch | v3 | Common to GND, throws to GPIO5/6/7. Live switching, debounced; no selector wired defaults to Hold F13. |
| Mode change mid-press safety | v3–v5.1 | Releases all keys and swallows that pedal press; F13 cannot stick. |
| Onboard LED mode color (blue/purple/amber) | v3–v5.1 | v3/v4/v5/v5.1 flash on change; v4+ also dim idle color. |
| Three momentary mode buttons | v4 | One button per mode on GPIO5/6/7 to GND. Two at once = fumble, ignored. |
| Mode saved to NVS flash, restored at boot | v4, v5, v5.1 | Survives power loss. First run defaults to Hold F13. One write per change, wear-leveled. |
| External RGB LED mirroring mode/state | v5 | Common-cathode on GPIO6/7/8 via 330Ω; common-anode flag included. |
| Single mode button, short press cycles | v5, v5.1 | GPIO5. F13 → Ctrl+Shift+M → Alt+A → … |
| Single button long press (1s) = back to Hold F13 | v5, v5.1 | "Get home without counting." |
| Three separate labeled LEDs | v5.1 | GPIO6 F13 / GPIO7 Teams-Discord / GPIO8 Zoom via 330Ω. Dim idle, bright on flash/active. |

**Shared wiring / settings (all versions)**

- Pedal tip → GPIO4, sleeve → GND, ring unconnected. No resistors needed for pedal/buttons/selector (internal pull-ups).
- Arduino IDE: ESP32S3 Dev Module, USB Mode USB-OTG (TinyUSB), USB CDC On Boot Enabled, Flash 4MB, PSRAM QSPI (not OPI).
- Avoided GPIO19/20 (USB) and strapping pins 0/3/45/46 for inputs.

**Supported Apps under Windows**
---
| App | Bind | Note |
|---|---|---|
| Discord | Ctrl+Shift+M | Enable/Disable Mute |
| Mumble | Keybind to F13 | PTT |
| QSO One | Keybind to F13 | PTT |
| Slack | Ctrl+Shift+M | Enable/Disable Mute |
| Teams | Ctrl+Shift+M | Enable/Disable Mute |
| TeamSpeak | Keybind to F13 | Enable/Disable Mute |
| Zoom | Alt+A | Enable/Disable Mute |

**Hardware**
---

Required
- ESP32-S3 SuperMini (Other hardware, but not tested: ESP32-S2, P4 & S31)
- Normally open, momentary foot switch.
- Soldering Iron
- Solder
- USB Data Cable.

Optional:
- Breadboard/Perfboard/Stripboard.
- Two wire cable (Foot switch may come short).
- 3.5 mm mono/stareo (TS/TRS) Plug.
- Stereo (TRS) jack.
- Kapton tape.
- Project enclosure.
- Heat Shrink.
- LED(s).
- Switch(s)/Button(s).

**Build and installation**
---

1. Hold `Boot` button on the ESP32, plug in USB cable, release button.
2. Download and open `foot_switch_ptt_v(x).ino` in Arduino IDE. It will ask to create a folder and move the sketch, Click OK
3. Set Arduino IDE options: ESP32S3 Dev Module, USB-OTG (TinyUSB), USB CDC On Boot Enabled, Flash 4MB, PSRAM QSPI.
4. Compile to check for errors.
5. Click Upload. Once Done, Windows should see a new device called `Foot Switch PTT`.
6. Short `GPIO04` to `GND`; Red LED illuminates when shorted. Serial Monitor at 115200 prints pressed/released.
7. Wire the pedal (`tip -> 4, sleeve -> GND`), open `foot-switch-v2-tester.html`, activate the switch to confirm F13 keycode detection.

It is highly recommend utilizing `foot-switch-v2-tester.html` for diagnostic testing. Its a local webpage that allows you to test the foot switch without risking unintended keybind triggers on the intended program and cause possible problems. 

**Assembly & Build Tips**
---
Direct soldering to the ESP32-S3 pads or prototyping PCB mounting can be used.
Incorporating a 3.5mm TRS jack/plug interface along with Kapton tape insulation beneath the module allows for convenient reuse of the foot switch in other applications.

<p align="center">
<img alt="ESP32 on PCB" src="https://github.com/qetuo/ESP32-S3-Foot-Switch/blob/main/Photo/IMG_0826-30.jpg?raw=true">
</p>

**Foot Switch Pinout & Terminal Connections**
---

v1-v5.1 - Foot Switch (TS)
```
- Foot switch plug tip    -> pad "4" (GPIO4)
- Foot switch plug sleeve -> pad "GND"
- Ring (if TRS plug)      -> leave unconnected 
```

v3 - SP3T Switch
```
- SP3T selector common      -> pad "GND"
- SP3T throw 1              -> pad "5" (GPIO5)  = Hold F13
- SP3T throw 2              -> pad "6" (GPIO6)  = Tap Ctrl+Shift+M
- SP3T throw 3              -> pad "7" (GPIO7)  = Tap Alt+A
```

v4 - 3 Button's
```
- Button 1 Hold F13         -> pad "5" (GPIO5) and GND
- Button 2 Tap Ctrl+Shift+M -> pad "6" (GPIO6) and GND
- Button 3 Tap Alt+A        -> pad "7" (GPIO7) and GND
```

v5 - One mode button/Common Cathode LED
```
- Mode button     -> GPIO5 and GND (normally-open momentary)
- External RGB LED (common cathode):
    - Red leg     -> 330 ohm resistor -> GPIO6
    - Green leg   -> 330 ohm resistor -> GPIO7
    - Blue leg    -> 330 ohm resistor -> GPIO8
    - Common leg  -> GND
```

V5.1 - One mode button/ 3 LED's
```
- LED 1 "F13"            -> 330 ohm resistor -> GPIO6
- LED 2 "Teams/Discord"  -> 330 ohm resistor -> GPIO7
- LED 3 "Zoom"           -> 330 ohm resistor -> GPIO8
- All LED cathodes (short leg / flat side)   -> GND.
```

**Other then a Foot Switch**
---
This is not only intended for a foot switch, but you can also use a hand switch like the Heil Sound HS-2.<br>
I have made a hand switch using an acorn toy capsule that you would get in a coin turn vending machine. Drill a hole in both ends, attach a momentary switch to the soft plastic top, 2 wire cord with a knot on the bottom , and a TS plug. Total cost is about $2.<br>
You could also wire up a old microphone.

**Troubleshooting**
---
- If your foot pedal comes pre wired with a TS/TRS plug, check with a multimeter on continuity, confirm which is the plug's tip and sleeve when open/released and closed when pressed. If it's a stereo (TRS) plug, leave the ring unconnected.
- LED red when released, off when pressed: your switch is normally-closed — flip SWITCH_ACTIVE_LOW to false and re-upload. An inverted LED state during activation indicates inverted logic polarity or improper switch wiring.
- COM port vanished after upload: normal for this board — hold BOOT, tap RESET, and it comes back for re-flashing.
- `foot-switch-v2-tester.html` sees F13 my app won't record it: The pedal is fine; that app's bind UI is the limit and might need a different key.
- Rapid flicker / Extra presses: It could be a few things. Contacts in your switch or plug are dirty and need to be cleaned with DeoxIt or similar contact cleaner. It could also be a long noisy cable, or you may need to tune the debounce in the code.
- I am using another board other than a S3 Super Mini. If you using a S2/S3/P4/S31: Use the USB port wired to the chip's native USB (some boards have two ports, one is just a serial bridge), and the onboard RGB LED pin varies by board, so `RGB_BUILTIN` may point elsewhere or the board may not have one. The external LEDs and buttons on GPIO4–8 carry over; just check those pads exist and aren't claimed by something onboard. Flash/PSRAM IDE settings also follow the specific board, not the 4MB/QSPI values.
- Can I use a ESP32-(WROOM-32 C3, C5, C6, H2)? — No. They have a built-in USB port, but it only handles serial console/flashing and JTAG debugging, so the HID keyboard class doesn't even compile for them. These could do the same job over Bluetooth LE HID instead, Have a look at <a href="https://github.com/csharp2a/esp32-bluetooth-foot-switch/tree/main">csharp2a's repo</a> for a Bluetooth version.

<br>
Code was made with the help of AI
