# smart-environment-controller
An embedded IoT firmware project built on the Nordic nRF52832 using Zephyr RTOS. The system combines PIR-based occupancy detection, ambient light sensing (VCNL4040), temperature and humidity monitoring (SHT40), OLED display output, and relay-controlled automation to provide intelligent lighting and climate control.
# Smart Environment Controller

A Zephyr RTOS-based embedded IoT project built on the Nordic nRF52832 Development Kit that automates room lighting and fan control using occupancy, ambient light, temperature, and humidity sensing.

---

## Overview

This project implements an intelligent environment control system that continuously monitors room conditions and automatically controls electrical appliances to improve comfort and energy efficiency.

The firmware combines multiple sensors using Zephyr RTOS and provides real-time monitoring through an OLED display and UART logging.

---

## Features

- PIR-based occupancy detection
- Ambient light sensing using VCNL4040
- Temperature and humidity monitoring using SHT40
- Automatic room lighting control
- Automatic fan control using relay
- Real-time OLED dashboard
- UART debugging output
- Occupancy scoring algorithm
- Hysteresis-based decision making to prevent relay and light flickering
- Modular firmware developed using Zephyr RTOS

---

## Hardware Used

| Component | Purpose |
|-----------|---------|
| Nordic nRF52832 DK | Main controller |
| SHT40 | Temperature & Humidity Sensor |
| VCNL4040 | Ambient Light Sensor |
| PIR Sensor | Occupancy Detection |
| SH1106 OLED Display (128×64) | User Interface |
| 5V Relay Module | Fan Control |
| LED | Lighting Simulation |
| Jumper Wires | Connections |

---

## Software Stack

- Zephyr RTOS
- Nordic nRF Connect SDK v3.2.1
- C Programming Language
- VS Code
- West Build System

---

## System Workflow

```
                PIR
                 │
                 ▼
      Occupancy Detection
                 │
                 ▼
      Occupancy Score Engine
                 │
     ┌───────────┴───────────┐
     ▼                       ▼
 Ambient Light          Temperature
 (VCNL4040)             (SHT40)
     │                       │
     ▼                       ▼
 LED Control          Relay Control
     │                       │
     └───────────┬───────────┘
                 ▼
          OLED Dashboard
                 │
                 ▼
           UART Monitoring
```

---

## Occupancy Algorithm

Instead of immediately declaring a room occupied or vacant, an occupancy score is maintained.

- Motion detected → Score increases
- No motion → Score gradually decreases
- Score ≥ 40 → Occupied
- Score ≤ 20 → Vacant

This prevents false triggering and frequent state changes.

---

## Lighting Logic

```
IF Room Occupied
    IF Lux < Threshold
        Light ON
    ELSE
        Light OFF
ELSE
    Light OFF
```

---

## Fan Control Logic

```
IF Room Occupied
    IF Temperature >= 30°C
        Fan ON
    ELSE IF Temperature <= 28°C
        Fan OFF
ELSE
    Fan OFF
```

Temperature hysteresis prevents continuous relay switching.

---

## OLED Dashboard

The OLED displays:

```
T: 28.4°C   H: 63%
Lux: 95     Score: 80
Light: ON   Fan: OFF
Climate: Warm
Action: Fan
```

---

## UART Output

Example serial output:

```
---------------------------------
Temperature : 29.3 C
Humidity    : 61 %
Lux         : 72.5 lux
Occupancy Score : 80
Occupied State : OCCUPIED
Climate : Warm
Action  : Fan Recommended
Light : ON
Fan : OFF
---------------------------------
```

---

## Project Structure

```
smart-environment-controller
│
├── boards/
│   └── nrf52dk_nrf52832.overlay
│
├── src/
│   └── main.c
│
├── prj.conf
├── CMakeLists.txt
├── README.md
└── images/
```

---

## Future Improvements

- Bluetooth Low Energy (BLE) monitoring
- Mobile application support
- MQTT integration
- Wi-Fi connectivity
- Cloud dashboard
- Data logging
- Motion prediction using machine learning
- Adaptive occupancy detection

---

## Learning Outcomes

Through this project, I gained hands-on experience with:

- Zephyr RTOS
- Embedded firmware development
- Nordic nRF52832 platform
- Device Tree configuration
- GPIO programming
- I²C communication
- Sensor interfacing
- OLED display integration
- Relay control
- Embedded debugging
- Real-time system design

---

## Author

**Chhavi Bhagat**

Electronics and Communication Engineering

Embedded Systems | IoT | Firmware Development | Zephyr RTOS

---

## License

This project is licensed under the MIT License.
