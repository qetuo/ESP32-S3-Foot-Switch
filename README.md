# ESP32-S3 Foot Switch


Full sketch provided in `foot_switch_ptt.ino`, with:
- GPIO4 pedal input with internal pull-up
- F13 raw HID key (0x68), key-down on press, key-up on release
- 25ms debounce
- Red onboard LED while pressed
- `SWITCH_ACTIVE_LOW` config for normally-open vs normally-closed switches
- USB device name "Foot Switch PTT"

Test steps:
1. Set the Arduino IDE options at the top of the sketch, then upload.
2. Windows should see a new device called **Foot Switch PTT**.
3. Jumper pad 4 to GND: LED red while touching, off when removed. Serial Monitor at 115200 prints pressed/released.
4. Wire the pedal (tip -> 4, sleeve -> GND), open the app's PTT keybind recorder, and step on it to bind F13.

If the LED is red when the pedal is released and off when pressed, the switch is normally-closed — flip `SWITCH_ACTIVE_LOW` to `false` and re-upload.




 Wiring:
    Foot switch plug tip    -> pad "4" (GPIO4)
    Foot switch plug sleeve -> pad "GND"
    Ring (if TRS plug)      -> leave unconnected

  Behaviour:
    Pedal pressed  -> F13 key-down, onboard LED red
    Pedal released -> F13 key-up,   onboard LED off
