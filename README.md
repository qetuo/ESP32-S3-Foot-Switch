# ESP32-S3 PTT Foot Switch - Designed for applications supporting custom keybinds for Push-To-Talk (PTT) activation.

**Hardware & Cost**
---
The system utilizes a <a href="https://www.amazon.com/s?k=esp32+s3">generic ESP32-S3 Super Mini</a> combined with a budget-friendly <a href="https://www.amazon.com/REDGOOSE-Momentary-Switch-250VAC-1NO1NC/dp/B0BVB7PV35/">momentary foot switch pedal</a>, costing roughly $10 in total.

**HID Keycode Mapping**
---
To prevent keybind conflicts with standard keyboard layouts, the non-standard HID usage code of F13 was used.<br>

**Full sketch provided in `esp-32-s3-foot_switch_ptt.ino`, with:**
---
- GPIO4 pedal input with internal pull-up
- F13 raw HID keycode (0x68), key-down state on press/close, key-up on release
- 25ms debounce.
- Red onboard LED indacates while pressed.
- `SWITCH_ACTIVE_LOW` configuration definition for normally-open (NO) vs normally-closed (NC) topologies
- USB HID Product String Descriptor set to "Foot Switch PTT"

**Arduino IDE settings:**
---
- Board: ESP32S3 Dev Module
- Flash Size: 4MB
- PSRAM: QSPI PSRAM (OPI will boot-loop)
- USB CDC On Boot: Enabled
- USB Mode: USB-OTG (TinyUSB)

**Build and installation steps:**
---
1. Download and open `esp-32-s3-foot_switch_ptt.ino` in Arduino IDE
2. Set the above Arduino IDE options at the top of the sketch, Compile, then upload.
3. Windows should see a new device called `Foot Switch PTT`.
4. Short `GPIO04` to `GND`; Red LED illuminates when shorted. Serial Monitor at 115200 prints pressed/released.
5. Wire the pedal (`tip -> 4, sleeve -> GND`), open `f13-pedal-tester.html`, activate the switch to confirm F13 keycode detection.

An inverted LED state during activation indicates inverted logic polarity or improper switch wiring.
I highly recommend utilizing `f13-pedal-test.html` for diagnostic testing. Its a local webpage that allows you to test the switch without risking unintended keybind triggers on the intended program and cause possable problems. 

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
<br>
Code was made with the help of AI
