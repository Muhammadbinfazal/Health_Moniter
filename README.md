[README.md](https://github.com/user-attachments/files/36834272/README.md)
# Smart Temperature, Pulse and HRV Monitor

An Arduino Uno project that measures **heart rate**, **heart rate variability (HRV)** and **non-contact skin temperature**, shows a live **pulse waveform** on a second screen, and sounds a **buzzer** when readings go out of range.

> **Disclaimer:** This is an educational prototype. It is not a medical device and must not be used for diagnosis or treatment decisions.

## Product demo

![Arduino health monitor product video (animated preview)](Ardino_Product_video.gif)

## Features

- Heart rate (BPM) from a MAX30102 optical sensor
- HRV (RMSSD) and a simple **NORMAL / HIGH** stress indicator, compared against your own resting baseline
- Non-contact skin temperature from an MLX90614 infrared sensor
- OLED 1: text readings (temperature, BPM, HRV, stress, status)
- OLED 2: live heartbeat waveform
- Buzzer and LED alerts for high temperature or abnormal heart rate, with an optional mute button
- Serial Plotter output of the pulse wave at 115200 baud

## Hardware

| Part | Notes |
|---|---|
| Arduino Uno (or compatible) | ATmega328P |
| MAX30102 | Heart-rate / pulse module |
| GY-906 (MLX90614) | Infrared temperature module |
| 2 x 0.96" SSD1306 OLED, 128x64, I2C | One for readings, one for the waveform |
| Active buzzer (5 V) | Use a 100 ohm resistor in series |
| Push button (optional) | Mute |
| Breadboard and jumper wires | |

## Wiring

All four I2C devices use their own pins, so the sketch uses **software I2C**.

| Device | SDA | SCL / SCK | Power |
|---|---|---|---|
| MAX30102 | 11 | 10 | 3.3 V |
| MLX90614 | 9 | 8 | 3.3 V |
| OLED 1 (readings) | 5 | 6 | 5 V |
| OLED 2 (waveform) | 3 | 4 | 5 V |

- Buzzer **+** to pin **7** (through 100 ohm), **-** to GND
- Mute button between pin **2** and GND (optional)
- Connect every GND to the Uno GND

## Software setup

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. Install the **U8g2** library (Sketch > Include Library > Manage Libraries).
3. Open `health_monitor/health_monitor.ino`.
4. Select **Arduino Uno** and your COM port, then upload.

No other libraries are needed: the MAX30102 and MLX90614 are read by built-in code.

## How to use

1. Power the Uno over USB.
2. Rest a fingertip **lightly** on the MAX30102 (do not press hard) and stay still.
3. After about 15 beats the baseline is saved and the status changes from `Calibrating` to `OK`.
4. Point the MLX90614 lens at your forehead or wrist from 1 to 3 cm to read skin temperature.
5. Watch the waveform on OLED 2, or open the Serial Plotter at 115200 baud.

## Alert conditions

The buzzer and LED are triggered when either condition holds:

- **Temperature:** average skin temperature above 38.0 C, or more than 1.5 C above the starting reading, for 3 readings in a row
- **Heart rate:** BPM more than 30 above or 20 below your calibrated baseline, for 3 beats in a row

Stress is shown as **HIGH** when current RMSSD falls below 70% of the baseline measured during calibration. This only appears on screen and does not trigger the buzzer.

## Limitations

- The baseline is stored in RAM only and is lost when the Uno restarts.
- The pulse is sampled at 100 samples per second, so beat timing and HRV are only accurate to about 10 ms. HRV is a rough estimate.
- The MLX90614 measures **skin** temperature, which is lower than core body temperature and depends on distance and ambient conditions.
- Finger pressure and movement affect heart-rate readings.
- Thresholds are design choices for this prototype, not clinical standards.

## Project structure

```
health_monitor/
  health_monitor.ino   Main sketch
README.md
```

## License

Add a license of your choice (for example MIT) before publishing.
