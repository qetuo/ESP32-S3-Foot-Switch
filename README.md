# ESP32-S3 PTT Foot Switch - Designed for applications supporting custom keybinds for Push-To-Talk (PTT) activation.

A simple, USB-powered foot switch interface utilizes a <a href="https://www.amazon.com/s?k=esp32+s3">Generic ESP32-S3 SuperMini</a> combined with a budget-friendly <a href="https://www.amazon.com/REDGOOSE-Momentary-Switch-250VAC-1NO1NC/dp/B0BVB7PV35/">Momentary foot switch pedal</a>, costing roughly $10 in total.
Utilizing `HIDkeyboard.io` and the ESP32-S3's USB-OTG (TinyUSB) it emulates the a key while a momentary footswitch is held down.


**Features**
---
Lite - `foot_switch_ptt_lite.ino`  
F13 Hold-to-Talk/Push-to-Talk only, transmit time-out timer (TOT), buzzer warning. No mode button, no mute modes, no external LEDs. For the operator who just wants a pedal.

Full - `foot_switch_ptt_v2.ino`
Everything: three modes, one mode button, mode saved to flash, TOT + buzzer, external LEDs. Short press cycles F13 -> Ctrl+Shift+M -> Alt+A; 1s long press jumps back to Hold F13. Tap modes toggle mute on pedal release; a 2s pedal hold in a tap mode resyncs the believed-mute LED and sends nothing.

Both: A pedal already down at plug-in is ignored until it is released and pressed again, so a stuck pedal cannot key at boot. TOT applies to F13 hold mode only, never to the tap mute modes.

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
- Stereo (TRS) jack.
- Kapton tape.
- Project enclosure.
- Heat Shrink.
- Momentary Button.
- LED(s).
- Resistors (47, 330, 470 ohm).
- PC Motherboard Buzzer or Piezo.
- NPN (2N2222 / BC337).
- 1N4148 Diode.


**Build and installation**
---

1. Hold `Boot` button on the ESP32, plug in USB cable, release button.
2. Download and open `foot_switch_ptt_(x).ino` in Arduino IDE. It will ask to create a folder and move the sketch, Click OK
3. Set Arduino IDE options: ESP32S3 Dev Module, USB-OTG (TinyUSB), USB CDC On Boot Enabled, Flash 4MB, QSPI PSRAM, 115200. (The sketch refuses to compile if USB Mode is wrong.)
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

***All Versions - Foot Switch (TS)***
```                          
  Pedal plug TIP ------------------------------ GPIO4
  Pedal plug SLEEVE --------------------------- GND
  Pedal plug RING (if TRS) ---- leave unconnected
  No resistor: sketch uses internal pull-up.

```
***Full - Mode button*** 
Function:  Short press cycles modes, 1s long press = Hold F13.
```
 Button -------------- GPIO5 ---- GND
``` 
Normally-open momentary, internal pull-up, no resistor. 4-pin tact switch: opposite pins are joined inside. GPIO to one side, GND to the other. Rotate 90 degrees if it reads always-on or never-on.



***Full - Three labeled LEDs (default, recommended)***
```
  GPIO6 ----[100 ohm]---->|---- GND   LED "F13" (blue)
  GPIO7 ----[150 ohm]---->|---- GND   LED "Teams/Discord" (green)
  GPIO8 ----[330 ohm]---->|---- GND   LED "Zoom" (amber)
  ( Anode long leg + ) ------( Cathode short leg - )
```
Current mode dim at idle, bright flash on change, full bright while pedal down / believed unmuted.
Other colors are fine; blue/green/white want the lower resistor values above, red/amber suit 330 ohm. 

***Full - Common Cathode LED***
```
  External RGB LED (common cathode):
  GPIO6 ----[100 ohm]---- RED leg   \
  GPIO7 ----[150 ohm]---- GREEN leg  >-- RGB LED
  GPIO8 ----[100 ohm]---- BLUE leg  /
  GND ------------------- COMMON leg
  Common-anode: COMMON to 3V3, 
```
To use this, you need to set two flags in your sketch to `true` 
```
LED_STYLE_RGB = true
LED_COMMON_ANODE = true.
```
Never wire an LED straight to a GPIO without a resistor. The onboard RGB LED mirrors mode/state either way, so external LEDs are optional.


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
Its Preferred to use a 2N2222 / BC337; BC547 or 2N3904 can work in a pinch.
Use the 5V pin, not 3V3 -- the 3V3 rail powers the ESP32 itself, so speaker current pulses are at risk browning out the chip.
How to tell speakers apart by resistance: a few ohms = magnetic speaker, open/very high = piezo.
Code: `BUZZER_ACTIVE = false` for passive speaker/piezo (tone at 2kHz); `true` only for an active buzzer with a built-in oscillator. No buzzer wired? Set `BUZZER_ENABLED = false`; TOT still works and the LED blinks during warning/lockout.


**Sketch Settings -  (Top of Sketch)**
---
| Setting | Flag | Description |
|---|---|---|
| `TOT_SECONDS`| `120` | Time-out limit. 0 disables TOT.
| `TOT_WARN_SECONDS` | `15` | Warning beeps start this early.
| `BUZZER_ENABLED` | `true` | `false` = silent, LED blink only.
| `BUZZER_ACTIVE` | `false` | `true` only for active buzzer.
| `SWITCH_ACTIVE_LOW` | `true` | `false` for normally-closed pedal.
| `LED_STYLE_RGB` | `false` | Full only; `true` = one RGB LED.
| `LED_COMMON_ANODE` | `false` | Full RGB only.

At the TOT limit, F13 is released for you and the pedal must be released before it will key again. If buzzer, warning beeps every 5s, then every 1s in the last 5s, with LED blink.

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
- Device manager doent see "Foot Switch PTT": Windows may show a generic HID name instead of "Foot Switch PTT"; that is cosmetic.
- Can I use a ESP32-(WROOM-32 C3, C5, C6, H2)? — No. They have a built-in USB port, but it only handles serial console/flashing and JTAG debugging, so the HID keyboard class doesn't even compile for them. These could do the same job over Bluetooth LE HID instead, Have a look at <a href="https://github.com/csharp2a/esp32-bluetooth-foot-switch/tree/main">csharp2a's repo</a> for a Bluetooth version.

<br>
Code was made with the help of AI
