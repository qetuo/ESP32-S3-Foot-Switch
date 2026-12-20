# ESP32-S3 PTT Foot Switch

Used on programs that allow use of a keybind to activate the PTT.<br>
The code is meant for a <a href="https://www.amazon.com/s?k=esp32+s3">Generic ESP32-S3 Super Mini</a> and a <a href="https://www.amazon.com/REDGOOSE-Momentary-Switch-250VAC-1NO1NC/dp/B0BVB7PV35/">cheap foot switch</a> total cost of around $10.</br>
The foot switch can be soldered directly ESP32 or can be soldered onto a scrap piece of PCB. Adding a 3.5mm jack, 3.5mm plug, and some kapton tape under the esp32, makes for easy removal and reuse of the foot switch.<br>
Standard keyboards dont use F13 and I chose to use it as a keybind for the switch.

<p align="center">
<img alt="ESP32 on PCB" src="https://github.com/qetuo/ESP32-S3-Foot-Switch/blob/main/Photo/IMG_0826-30.jpg?raw=true">
</p>

Full sketch provided in `esp-32-s3-foot_switch_ptt.ino`, with:
- GPIO4 pedal input with internal pull-up
- F13 raw HID key (0x68), key-down on press, key-up on release
- 25ms debounce
- Red onboard LED while pressed
- `SWITCH_ACTIVE_LOW` config for normally-open vs normally-closed switches
- USB device name "Foot Switch PTT"

Arduino IDE settings:
- Board: ESP32S3 Dev Module
- Flash Size: 4MB
- PSRAM: QSPI PSRAM (OPI will boot-loop)
- USB CDC On Boot: Enabled
- USB Mode: USB-OTG (TinyUSB)

Test steps:
1. Set the Arduino IDE options at the top of the sketch, then upload.
2. Windows should see a new device called **Foot Switch PTT**.
3. Jumper pad 4 to GND: LED red while touching, off when removed. Serial Monitor at 115200 prints pressed/released.
4. Wire the pedal (tip -> 4, sleeve -> GND), open the app's PTT keybind recorder, and step on it to bind F13.

If the LED is red when the pedal is released and off when pressed, the switch is normally-closed — flip `SWITCH_ACTIVE_LOW` to `false` and re-upload.

Wiring:
```
- Foot switch plug tip    -> pad "4" (GPIO4)
- Foot switch plug sleeve -> pad "GND"
- Ring (if TRS plug)      -> leave unconnected 
```

Behaviour:
```
- Pedal pressed  -> F13 key-down, onboard LED red
- Pedal released -> F13 key-up,   onboard LED off 
```
<br><br><br>
Code was made with the help of AI
