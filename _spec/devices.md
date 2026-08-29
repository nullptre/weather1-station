# Weather Station — Device List

## System Overview

The weather station consists of:

- 2 × outdoor transmitter units
- 1 × indoor receiver/display unit

---

## 1. Outdoor Transmitter Unit

Two identical transmitter units are used.

### Microcontroller

- **Seeed Studio XIAO nRF52840**
  - MCU: Nordic nRF52840
  - Logic voltage: 3.3 V
  - USB-C interface
  - Used as the main controller
  - Selected for low-power operation

### Radio Module

- **CC1101 433 MHz RF transceiver module**
  - SPI interface
  - Used to transmit measurements to the indoor receiver
  - External 433 MHz antenna

### Temperature and Humidity Sensor

- **Adafruit STEMMA QT SHT45**
  - Sensor: Sensirion SHT45
  - Interface: I²C
  - Measures:
    - Temperature
    - Relative humidity
  - STEMMA QT / Qwiic connector

### Power Supply

- **3 × AAA primary lithium batteries (or NiMH rechargeable batteries)**
  - Nominal pack voltage: 4.5 V (or 3.6V)
  - Intended for outdoor operation

### Voltage Regulator

- **TLV62569 3.3 V buck converter module**
  - Output: 3.3 V
  - Supplies regulated power from the battery pack
  - Used for low-power battery operation

---

## 2. Indoor Receiver / Display Unit

One receiver unit is used.

### Microcontroller

- **Seeed Studio XIAO nRF52840**
  - MCU: Nordic nRF52840
  - Logic voltage: 3.3 V
  - USB-C interface
  - Receives and processes measurements
  - Stores calibration/configuration data

### Radio Module

- **CC1101 433 MHz RF transceiver module**
  - SPI interface
  - Receives data from both outdoor transmitters
  - External 433 MHz antenna

### Pressure Sensor

- **WaveShare BMP390 Module**
  - Interface: I²C

### Display

- **Waveshare 4.2-inch e-Paper display**
  - Board revision: Rev 2.2
  - Used as the primary weather-station display
  - Low static power consumption

### Power Supply

- **3 × AA batteries**
  - Used as the receiver's primary power source

### Voltage Regulator

- **TLV62569 3.3 V buck converter module**
  - Output: 3.3 V
  - Supplies the receiver electronics

## 4. Device Quantities

| Device | Quantity | Used In |
|---|---:|---|
| Seeed Studio XIAO nRF52840 | 3 | 2 transmitters + receiver |
| CC1101 433 MHz module | 3 | 2 transmitters + receiver |
| SHT45 temperature/humidity sensor | 2 | Transmitters |
| Pressure sensor | 1 | Receiver |
| Waveshare 4.2" e-Paper display Rev 2.2 | 1 | Receiver |
| TLV62569 3.3 V buck converter | 3 | All units |
| 433 MHz antenna | 3 | All radio modules |
| AAA lithium battery | 6 | Transmitters |
| AA battery | 3 | Receiver |