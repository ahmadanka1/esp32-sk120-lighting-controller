# ESP32 + XY-SK120 house lighting controller

Runs 12 V LED house lamps from a 100 Ah gel battery through an XY-SK120 buck-boost converter, with an ESP32 web dashboard.

![Dashboard (sample data)](esp32-sk120-lighting-controller/docs/dashboard.png)

## Features
- Stable output while the battery voltage changes (7-18 V adjustable, keep about 12-13 V for 12 V lamps)
- Battery voltage and level, output readings, 5 min and 24 h charts, CSV log
- Lights on/off, current limit, low-battery cutoff and reconnect
- Night schedule: dim, switch off, switch on
- Temperature-controlled extra fan through a relay
- House WiFi/LAN with a fallback hotspot (`http://192.168.4.1`)
- ESP32 speed selector (80 / 240 MHz)

## Wiring
![Wiring diagram](esp32-sk120-lighting-controller/docs/wiring.svg)

| From | To |
|---|---|
| Battery + | LED meter, then switch |
| Switch output | SK120 IN+, relay COM |
| Battery - | LED meter -, fan -, SK120 IN- |
| SK120 OUT+ / OUT- | LED lamps |
| SK120 5V / GND | ESP32 VIN / GND |
| SK120 TX / RX | ESP32 GPIO16 / GPIO17 |
| Relay + / - / S | ESP32 VIN / GND / GPIO25 |
| Relay NO | Fan + |

LED meter wire colours differ between models, so check the label on yours. Check which serial pin is 5V and GND with a multimeter before connecting. Unplug the 5V wire before connecting USB.

## Setup
1. SK120: baud code 6 (115200), address 1.
2. Arduino IDE with the **esp32 by Espressif Systems** board package. Board: **ESP32 Dev Module**.
3. Copy `lighting_controller/secrets.example.h` to `lighting_controller/secrets.h` and fill it in. It is git-ignored.
4. Open `lighting_controller/lighting_controller.ino` and upload.

## Current limitations
- Battery level is a simple voltage rule (12 V and up shows 100%) and reads much higher than the real charge.
- Charging is only guessed from the voltage (13.2 V and up).
- Changes made on the SK120 buttons can be overwritten by the ESP32.
- The default 7 V cutoff is very low for a gel battery and can damage it. About 10.5-11 V is safer.
- **No fuse or breaker is fitted yet.** A short on the battery side can start a fire.

## Planned enhancements
- [ ] Read-only monitor page and a separate admin panel with its own login
- [ ] More precise battery percentage
- [ ] Setting to let changes made on the device override the ESP32
- [ ] Reliable detection of a connected charger and charging state
- [ ] Fuse or DC circuit breaker at the battery +
