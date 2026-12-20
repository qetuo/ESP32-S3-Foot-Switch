# ESP32-S3 PTT Foot Switch - Designed for applications supporting custom keybinds for Push-To-Talk (PTT) activation.

<br>**Hardware & Cost**<br>
This code uses a <a href="https://www.amazon.com/s?k=esp32+s3">generic ESP32-S3 Super Mini</a> combined with a budget-friendly <a href="https://www.amazon.com/REDGOOSE-Momentary-Switch-250VAC-1NO1NC/dp/B0BVB7PV35/">momentary foot switch pedal</a>, costing roughly $10 in total.

**Assembly & Build Tips**<br>
You can solder the foot switch directly to the ESP32 or attach it via a small piece of scrap PCB.
Incorporating a 3.5mm jack and plug along with Kapton tape under the ESP32 allows for convenient disassembly and reusing the foot switch.

<p align="center">
<img alt="ESP32 on PCB" src="https://github.com/qetuo/ESP32-S3-Foot-Switch/blob/main/Photo/IMG_0826-30.jpg?raw=true">
</p>

**Keybinding Choice**<br>
Since standard keyboards rarely feature an F13 key, it was selected as the dedicated keybind for the switch.<br>

**Full sketch provided in `esp-32-s3-foot_switch_ptt.ino`, with:**
- GPIO4 pedal input with internal pull-up
- F13 raw HID key (0x68), key-down on press, key-up on release
- 25ms debounce
- Red onboard LED while pressed
- `SWITCH_ACTIVE_LOW` config for normally-open vs normally-closed switches
- USB device name "Foot Switch PTT"

**Arduino IDE settings:**
- Board: ESP32S3 Dev Module
- Flash Size: 4MB
- PSRAM: QSPI PSRAM (OPI will boot-loop)
- USB CDC On Boot: Enabled
- USB Mode: USB-OTG (TinyUSB)

**Test steps:**
1. Set the Arduino IDE options at the top of the sketch, then upload.
2. Windows should see a new device called **Foot Switch PTT**.
3. Jump pad `4` to `GND`: LED `red` while touching, `off` when removed. Serial Monitor at 115200 prints pressed/released.
4. Wire the pedal (tip -> 4, sleeve -> GND), open `f13-pedal-tester.html`, and step on the pedal to see if F13 is keybind.

If the LED is red when the pedal is released and off when pressed, You may have your wiring backwards.
I highly recommend you use `f13-pedal-test.html` its a local webpage that allows you to test the keybind without having to open a the intended program and possibly cause a problem. 

**Wiring:**
```
- Foot switch plug tip    -> pad "4" (GPIO4)
- Foot switch plug sleeve -> pad "GND"
- Ring (if TRS plug)      -> leave unconnected 
```

**Behaviour:**
```
- Pedal pressed  -> F13 key-down, onboard LED red
- Pedal released -> F13 key-up,   onboard LED off 
```
<br>
Code was made with the help of AI
