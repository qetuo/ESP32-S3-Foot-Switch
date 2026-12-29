# ESP32-S3 PTT Foot Switch - Designed for applications supporting custom keybinds for Push-To-Talk (PTT) activation.
<p align="center"><img src="https://github.com/qetuo/ESP32-S3-Foot-Switch/blob/main/Photo/petal_red_200x.png?raw=true" alt="Petal"></p>
A simple, USB-powered foot switch interface utilizes a <a href="https://www.amazon.com/s?k=esp32+s3">Generic ESP32-S3 SuperMini</a> combined with a budget-friendly <a href="https://www.amazon.com/REDGOOSE-Momentary-Switch-250VAC-1NO1NC/dp/B0BVB7PV35/">Momentary foot switch pedal</a>, costing roughly $10 in total.
Utilizing the ESP32 Arduino core's `USBHIDKeyboard` and the ESP32-S3's USB-OTG (TinyUSB), it emulates a key while a momentary footswitch is held down.

**Features**
---
| Lite `foot_switch_ptt_lite.ino` ||
|---|---|
| F13 (programmable F13-F24) | Hold-to-Talk/Push-to-Talk only |
| Serial configuration | Optional - Type `help` for commands |
| Settings | All settings are saved to Flash |
| Transmit time-out timer (TOT) | Serial-set seconds or off, 120(D); warning lead time also serial-set, 15s(D) |														  
| Buzzer warning | TOT warning at time choosen in settings |
| 6-char LED morse |  LED blinks the 6 characters you chose in morse on in the Serial configuration |
| Roger beep | Off by Default |

For the operator who just wants a pedal.

| Full Display `foot_switch_ptt_full_display.ino` ||
|---|---|
| Display Configurable | SSD1306 128x64 or 128x32, picked at first boot - Saves in Flash |
| First Boot | Asks display size, then "Set up device?" (Yes opens settings menu, No goes home) - Saves in Flash; serial `setup` re-runs it |
| Four modes | F13 - Ctrl+Shift+M - Alt+A - Hardware/Radio, Saves in flash |
| Programable Key | F13-F24 + Space |
| Rotary Encoder | Turn = menu/value, click = select, long-press = home / pedal lock, triple-click = menu lock |
| Serial configuration | Optional |
| TOT | On screen and audio Reminder, Off, 30, 60, 90, 120(D), 180, 240, 300  |
| Buzzer | Used for ID, Roger, and TOT |
| Callsign | Input up to 6 characters (A-Z, 0-9, /) |
| Show Call | Off by default; shows callsign in home title when on |
| 6-char LED morse | LED blinks the 6 characters you choose in morse on boot |
| Roger beep | Off(D) On |
| ID reminder | On screen and audio reminder |
| Rig PTT | Disables the computer input and passes thru the pedal to a Radio via another Jack |
| Lock out modes | Lock out screen and or Pedal (Three Clicks/Long Press)|
| SBT | Screen blank timer, Off 30(D), 60 |
| Flip SCN | Flips the orientation of the screen |
| Stats | Transmissions, airtime, duty cycle, longest TX, mute toggles, TOT hits |
| Last TX | Duration of last transmission on home screen (hold modes only) |
| Diagnostics | Diagnostics and Info |

Both: A pedal already down at plug-in is ignored until it is released and pressed again, so a stuck pedal cannot key at boot. TOT applies to hold-to-talk modes only (key-hold, and Rig PTT on Full Display), never to the tap mute modes.

<p align="center"><img src="https://github.com/qetuo/ESP32-S3-Foot-Switch/blob/main/Photo/display_screens.png?raw=true" alt="Screenshots"></p>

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

**Hardware/Tools**
---
Required
- ESP32-S3 SuperMini (Other hardware, but not tested: ESP32-S2, P4 & S31).
- Normally open, momentary foot switch.
- Soldering Iron.
- Solder.
- USB Data Cable.


Optional:
- Breadboard/Perfboard/Stripboard.
- Two wire cable (Foot switch may come short).
- 3.5 mm mono/stereo (TS/TRS) Plug.
- 2 Stereo (TRS) jacks.
- Kapton tape.
- Project enclosure.
- Heat Shrink.
- SSD1306 OLED module, I2C, 128x64 or 128x32 (size picked at first boot; address 0x3C or 0x3D auto-detected). SSD1306 only -- SH1106 modules are not supported and will look wrong/fail.
- Resistors (47(1/2W), 100, 330, 470 ohm).
- PC Motherboard Buzzer or Piezo.
- NPN (2N2222 / BC337).
- 1N4148 Diode.
- EC11 Rotary encoder with push switch, detented
- 4N25 Optoisolator

# Build and installation

**SOFTWARE SETUP**
---
 
1. Arduino IDE: install ESP32 board support if needed.
2. Library Manager: install "Adafruit SSD1306" (accept its dependency "Adafruit GFX Library").
3. Open foot_switch_ptt_full_display.ino (or foot_switch_ptt_lite.ino). It might ask to move to a sketch folder. Display size is picked at first boot, no code edit needed.
4. Tools menu (exact labels):<br>
     Board: ESP32S3 Dev Module<br>
     USB Mode: USB-OTG (TinyUSB)<br>
     USB CDC On Boot: Enabled<br>
     Flash Size: 4MB (32Mb)<br>
     PSRAM: QSPI PSRAM (not OPI; can boot-loop)<br>
     USB Firmware MSC On Boot: Disabled<br>
     USB DFU On Boot: Disabled<br>
   The sketch refuses to compile if USB Mode is wrong. If the COM port vanishes after upload: hold `BOOT`, tap `RESET`, it returns for reflashing.
5. Upload. Expect home screen: "Foot Switch PTT", mode, Roger/Buzzer line, TOT line. Serial Monitor `115200` should print `ready + mode`; `help` lists serial commands. If it prints `SSD1306 not found at 0x3C or 0x3D`, check SDA/SCL/VCC/GND and that the module is SSD1306 (address is auto-detected). Display steps are not needed for Lite.<br><br>
Keep Teams/Discord/Zoom unfocused while testing tap modes so a chord does not toggle a real call. Use a key tester page or Notepad to watch keys. NOTE the Space key caveat: if Key = Space, holding the pedal scrolls/types in the focused window -- that is expected for Space; F13 (default) does nothing in normal apps.
6. On first boot (Full Display) you will be asked your screen size (128x64 or 128x32), then whether to set up the device. Yes opens the settings menu; No goes home. Either way it only asks once. If serial console prints "SSD1306 not found at 0x3C or 0x3D": The code is running fine and it's wiring, power, wrong module type, or isnt functioning.
7. Short `GPIO04` to `GND`; Red LED illuminates when shorted. Serial Monitor at 115200 prints pressed/released.
8. Wire the pedal (`tip -> 4, sleeve -> GND`), open `foot-switch-v2-tester.html`, activate the switch to confirm F13 keycode detection.

It is highly recommend utilizing `foot-switch-v2-tester.html` for diagnostic testing. Its a local webpage that allows you to test the foot switch without risking unintended keybind triggers on the intended program and cause possible problems. 

**Assembly & Build Tips**
---
Direct soldering to the ESP32-S3 pads or prototyping PCB mounting can be used on the Lite Version, Full will need to have a board to solder to. Incorporating a 3.5mm TRS jack/plug interface along with Kapton tape insulation beneath the module allows for convenient reuse of the foot switch in other applications.

<p align="center">
<img alt="ESP32 on PCB" src="https://github.com/qetuo/ESP32-S3-Foot-Switch/blob/main/Photo/IMG_0826-30.jpg?raw=true">
</p>

**HARDWARE WIREING**
---

***All Versions - Foot Switch (TS)***
```                          
Pedal plug TIP ------------------------------ GPIO4
Pedal plug SLEEVE --------------------------- GND
Pedal plug RING (if TRS) -------------------- Leave Unconnected

```

***SSD1306 OLED module***
```
GPIO1 -------------------- OLED SDA
GPIO2 -------------------- OLED SCL
3V3 ---------------------- OLED VCC
GND ---------------------- OLED GND
````

***EC11 Rotery Encoder***
```
GPIO10 ------------------ EC11 A 
GPIO11 ------------------ EC11 B  
GPIO12 ------------------ EC11 Push  
GND --------------------- EC11 Common  
```

***Rig PTT***
```
GPIO13 --- [330 ohm] --- Pin 1
Pin 2 ------------------ GND
Pin 5 ------------------ Jack Tip
Pin 4 ------------------ Jack Sleeve
```
Most radios key by pulling PTT to ground; the 4N25 output does exactly that, fully isolated (no shared ground with the radio). ~50mA/30V max; for a heavier PTT line let the opto drive a small relay.

***Time out Timer Buzzer, Passive Speaker 12 ohm mini speaker (magnetic, needs transistor)***

```
                        5V (board pin)
                         |
                      [47 ohm]   1/2W preferred; limits
                         |       a 12 ohm speaker to ~80mA
                         +---------+
                         |         |
                      [speaker]  [1N4148 diode]
                         |       stripe ^ toward 5V
                         +---------+
                         |
Buzzer GPIO --[470]-- base
                       \  NPN (2N2222 / BC337)
                        collector (to speaker, above)
                        emitter
                         |
                         GND
```

***BUZZER, PIEZO (high impedance, direct drive)***
```
Buzzer GPIO ----[100 ohm]----( piezo )---- GND
                               + if marked
```
Its Preferred to use a 2N2222 / BC337; BC547 or 2N3904 can work in a pinch.<br>
Use the 5V pin, not 3V3 -- the 3V3 rail powers the ESP32 itself, so speaker current pulses are at risk browning out the chip.<br>
How to tell speakers apart by resistance: a few ohms = magnetic speaker, open/very high = piezo.<br>
Code: `BUZZER_ACTIVE = false` for passive speaker/piezo (tone at 2kHz); `true` only for an active buzzer with a built-in oscillator. No buzzer wired? Serial `buzzer off` (or Buzzer menu item); TOT still works and the LED/screen blink during warning/lockout. Buzzer pin: GPIO5 on Lite, GPIO9 on Full Display.


Serial Monitor, 115200, type help
```
show                  current settings
tot <sec|off>         Time-out timer (default 120)
warn <sec>            Warning lead time (default 15)
buzzer on/off         Default on
roger on/off          Beep on unkey — OFF by default (#5)
idremind on/off       ID reminder — OFF by default (#1)
idmin <min>           Reminder interval (default 10)
key f13..f24|space    PTT key (Full Display; Lite f13..f24)
id <callsign>         Up to 6 chars, Morse flash (below)
morse                 Flash callsign now
showcall on/off       Full Display: callsign in title
sbt off|30|60         Full Display: screen blank timer
flip on/off           Full Display: flip screen 180
pedal norm|inv        Full Display: pedal polarity
setup                 Full Display: re-run first-boot setup
reset                 Resets back to defaults (Full Display: setup questions return)
```
At the TOT limit, the PTT key / Rig PTT output is released for you and the pedal must be released before it will key again. If buzzer, warning beeps every 5s, then every 1s in the last 5s, with LED blink.
**Other then a Foot Switch**
---
This is not only intended for a foot switch, but you can also use a hand switch like the Heil Sound HS-2.<br>
I have made a hand switch using an acorn toy capsule that you would get in a coin turn vending machine. Drill a hole in both ends, attach a momentary switch to the soft plastic top, 2 wire cord with a knot on the bottom , and a TS plug. Total cost is about $2.<br>
You could also wire up a old microphone.

**Troubleshooting**
---
- If your foot pedal comes pre wired with a TS/TRS plug, check with a multimeter on continuity, confirm which is the plug's tip and sleeve when open/released and closed when pressed. If it's a stereo (TRS) plug, leave the ring unconnected.
- LED red when released, off when pressed: your switch is normally-closed — Lite: flip SWITCH_ACTIVE_LOW to false and re-upload. Full Display: set Pedal = Inverted in the menu (or serial `pedal inv`), no re-upload. An inverted LED state during activation indicates inverted logic polarity or improper switch wiring.
- COM port vanished after upload: normal for this board — hold BOOT, tap RESET, and it comes back for re-flashing.
- `foot-switch-v2-tester.html` sees F13 my app won't record it: The pedal is fine; that app's bind UI is the limit and might need a different key.
- Rapid flicker / Extra presses: It could be a few things. Contacts in your switch or plug are dirty and need to be cleaned with DeoxIt or similar contact cleaner. It could also be a long noisy cable, or you may need to tune the debounce in the code.
- I am using another board other than a S3 Super Mini. If you using a S2/S3/P4/S31: Use the USB port wired to the chip's native USB (some boards have two ports, one is just a serial bridge), and the onboard RGB LED pin varies by board, so `RGB_BUILTIN` may point elsewhere or the board may not have one. The pedal/buzzer/encoder/display pins carry over; just check those pads exist and aren't claimed by something onboard. Flash/PSRAM IDE settings also follow the specific board, not the 4MB/QSPI values.
- Device manager doent see "Foot Switch PTT": Windows may show a generic HID name instead of "Foot Switch PTT"; that is cosmetic.
- The serial console prints "SSD1306 not found at 0x3C or 0x3D": If that message prints, the code is running fine and it's wiring, power, wrong module type, or isnt functioning.
- Can I use a ESP32-(WROOM-32 C3, C5, C6, H2)? — No. They have a built-in USB port, but it only handles serial console/flashing and JTAG debugging, so the HID keyboard class doesn't even compile for them. These could do the same job over Bluetooth LE HID instead, Have a look at <a href="https://github.com/csharp2a/esp32-bluetooth-foot-switch/tree/main">csharp2a's repo</a> for a Bluetooth version.
<br>
CC BY-NC-SA<br>
Code was made with the help of AI
