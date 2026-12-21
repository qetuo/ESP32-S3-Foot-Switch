# ESP32-S3 PTT Foot Switch - Designed for applications supporting custom keybinds for Push-To-Talk (PTT) activation.

**Hardware & Cost**
---
The system utilizes a <a href="https://www.amazon.com/s?k=esp32+s3">generic ESP32-S3 Super Mini</a> combined with a budget-friendly <a href="https://www.amazon.com/REDGOOSE-Momentary-Switch-250VAC-1NO1NC/dp/B0BVB7PV35/">momentary foot switch pedal</a>, costing roughly $10 in total.

**HID Keycode Mapping**
---
To prevent keybind conflicts with standard keyboard layouts, the non-standard HID usage code of F13 was used.<br>

**esp32-s3_foot_switch_ptt.ino**
---
- GPIO4 pedal input with internal pull-up
- F13 raw HID keycode (0x68), key-down state on press/close, key-up on release
- 25ms debounce.
- Red onboard LED indacates while pressed.
- `SWITCH_ACTIVE_LOW` configuration definition for normally-open (NO) vs normally-closed (NC) topologies
- USB HID Product String Descriptor set to "Foot Switch PTT"

**Arduino IDE settings for S3:**
---
- Board: ESP32S3 Dev Module
- Flash Size: 4MB
- PSRAM: QSPI PSRAM (OPI will boot-loop)
- USB CDC On Boot: Enabled
- USB Mode: USB-OTG (TinyUSB)

**Build and installation steps:**
---
1. Hold Boot button and Plug-in USB.
2. Download and open `esp32-s3_foot_switch_ptt.ino` in Arduino IDE.
3. Set the above Arduino IDE options at the top of the sketch, Compile, then upload.
4. Windows should see a new device called `Foot Switch PTT`.
5. Short `GPIO04` to `GND`; Red LED illuminates when shorted. Serial Monitor at 115200 prints pressed/released.
6. Wire the pedal (`tip -> 4, sleeve -> GND`), open `f13-pedal-tester.html`, activate the switch to confirm F13 keycode detection.

It is highly recommend utilizing `f13-pedal-test.html` for diagnostic testing. Its a local webpage that allows you to test the foot switch without risking unintended keybind triggers on the intended program and cause possible problems. 

**Assembly & Build Tips**
---
Direct soldering to the ESP32-S3 pads or prototyping PCB mounting can be used.
Incorporating a 3.5mm TRS jack/plug interface along with Kapton tape insulation beneath the module allows for convenient reuse of the foot switch in other applications.

<p align="center">
<img alt="ESP32 on PCB" src="https://github.com/qetuo/ESP32-S3-Foot-Switch/blob/main/Photo/IMG_0826-30.jpg?raw=true">
</p>


**Pinout & Terminal Connections**
---
```
- Foot switch plug tip    -> pad "4" (GPIO4)
- Foot switch plug sleeve -> pad "GND"
- Ring (if TRS plug)      -> leave unconnected 
```

**Functional Operation**
---
```
- Pedal pressed  -> F13 key-down, onboard LED red
- Pedal released -> F13 key-up,   onboard LED off 
```
**Other Uses**
---
This is not only intended for a foot switch, but you can also use a hand switch like the Heil Sound HS-2.<br>
I have made a hand switch using an acorn toy capsule that you would get in a coin turn vending machine. Drill a hole in both ends, attach a momentary switch to the soft plastic top, 2 wire cord with a knot on the bottom , and a TS plug. Total cost is about $2.<br>
You could also wire up a old microphone.

**Troubleshooting**
---
- If your foot pedal comes pre wired with a TS/TRS plug, check with a multimeter on continuity, confirm which is the the plug's tip and sleeve when open/released and closed when pressed. If it's a stereo (TRS) plug, leave the ring unconnected.
- LED red when released, off when pressed: your switch is normally-closed — flip SWITCH_ACTIVE_LOW to false and re-upload. An inverted LED state during activation indicates inverted logic polarity or improper switch wiring.
- COM port vanished after upload: normal for this board — hold BOOT, tap RESET, and it comes back for reflashing.
-  `f13-pedal-test.html` sees F13 my app won't record it: the pedal is fine; that app's bind UI is the limit and might need a different key.
-  Rapid flicker / extra presses: It could be a few things. Contacts in your switch or plug are dirty and need to be cleaned with DeoxIt or similar contact cleaner. It could also be a long noisy cable, or you may need to tune the debounce in the code.

<br>
Code was made with the help of AI
