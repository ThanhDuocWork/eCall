# Raspberry Pi 4 pin assignment (eCall)

Pin usage on the Raspberry Pi 4 40-pin header for eCall. Pin numbers are physical header pins (1–40). GPIO numbers are BCM numbers.

| Status | Meaning |
|---|---|
| **Used** | Used by the current code or the agreed contract |
| *Reserved* | Kept free for a planned function; no code uses it yet |
| Free | Not assigned |

## 1. Pins in use

| Pin | GPIO | Function | Connected to | Used by |
|---|---|---|---|---|
| 8 | GPIO14 | UART TXD (PL011, `/dev/serial0`) | ESP32 UART2 RX, **GPIO25** | OtaMgrSrv |
| 10 | GPIO15 | UART RXD (PL011, `/dev/serial0`) | ESP32 UART2 TX, **GPIO26** | OtaMgrSrv |
| 6 | — | GND | ESP32 GND (**required**, common ground) | — |

Link settings: 115200 8N1, no flow control, 3.3 V on both sides, no level shifter. See [tracking/OTA_UART_Protocol.md](tracking/OTA_UART_Protocol.md) §1.

Wiring:

```
 Raspberry Pi 4                         ESP32 (UWB DW3000 board)
 pin 8  GPIO14 TXD  ───────────────────►  GPIO25  UART2 RX
 pin 10 GPIO15 RXD  ◄───────────────────  GPIO26  UART2 TX
 pin 6  GND         ────────────────────  GND
```

- Cross TX and RX. Never connect TX to TX.
- Do not use ESP32 UART0 (GPIO1/GPIO3): the ROM boot log and flashing use it.
- Power the ESP32 from its own USB port. If you power it from Pi pin 2 or 4 (5 V) instead, connect it to the ESP32 5V/VIN pin, never to its 3V3 pin, and keep the common GND.

## 2. Pi configuration for the UART

`/boot/firmware/config.txt`:

```
enable_uart=1
dtoverlay=disable-bt
```

Then:

1. `sudo raspi-config` → Interface Options → Serial Port → login shell **No**, serial hardware **Yes**.
2. Reboot.
3. Run `ls -l /dev/serial0`. The expected result is `/dev/serial0 -> ttyAMA0`.

`dtoverlay=disable-bt` moves the PL011 UART to GPIO14/15 and disables Bluetooth.

To keep Bluetooth, use `dtoverlay=uart3` instead, and wire as follows:

| Pi pin | Pi GPIO | Function | ESP32 side |
|---|---|---|---|
| 7 | GPIO4 | TXD | to ESP32 RX |
| 29 | GPIO5 | RXD | from ESP32 TX |

Then start the service with the new device, for example `sudo ./OtaMgrSrv /dev/ttyAMA1` (the device name may differ; check with `ls /dev/ttyAMA*`).

## 3. Reserved (planned, not wired in code)

HMI keys come from stdin today (`s`, `c`, `h`), and the LED pattern command (`531 HMI_SET_LED_PATTERN`) is simulated. If physical buttons and LEDs are added, use these pins. None of them conflicts with the UART, I2C or SPI pins.

| Pin | GPIO | Planned function | Notes |
|---|---|---|---|
| 11 | GPIO17 | *SOS button* (`s`) | Input, pull-up, active low, button to GND |
| 13 | GPIO27 | *Cancel button* (`c`) | Input, pull-up, active low |
| 15 | GPIO22 | *Hang-up button* (`h`) | Input, pull-up, active low |
| 38 | GPIO20 | *Status LED 1* | Output, through a 330 Ω resistor to the LED, LED to GND. GPIO20 is the pin used in `Utils/GpioRaspberryPi/Example/TestGpio.cpp`. |
| 40 | GPIO21 | *Status LED 2* | Output, 330 Ω. GPIO21 is the pin used in `Utils/GpioRaspberryPi/Example/TestGpio.cpp`. |
| 16 | GPIO23 | *ESP32 EN (reset)* | Optional. Output, open-drain style (drive low to reset). Lets the Pi reset the MCU when the link is lost. |

Each GPIO pin is 3.3 V, with at most about 16 mA per pin. Never connect 5 V to a GPIO pin.

**Note for `Utils/GpioRaspberryPi` (sysfs).** On Raspberry Pi OS / Debian 13 with kernel 6.6 or later, the sysfs GPIO numbers are offset (on a Pi 4, BCM GPIO n is usually `gpio(512 + n)` under `/sys/class/gpio`). Sysfs GPIO is also deprecated. Check the base with `cat /sys/class/gpio/gpiochip*/base`, or move to libgpiod, before wiring buttons or LEDs.

## 4. Full header map

| Function | GPIO | Pin | Pin | GPIO | Function |
|---|---|---|---|---|---|
| 3V3 | — | 1 | 2 | — | 5V |
| I2C1 SDA, Free | GPIO2 | 3 | 4 | — | 5V |
| I2C1 SCL, Free | GPIO3 | 5 | 6 | — | **GND → ESP32 GND** |
| Free | GPIO4 | 7 | 8 | GPIO14 | **UART TXD → ESP32 GPIO25** |
| GND | — | 9 | 10 | GPIO15 | **UART RXD ← ESP32 GPIO26** |
| *SOS button* | GPIO17 | 11 | 12 | GPIO18 | Free (PCM CLK / PWM0) |
| *Cancel button* | GPIO27 | 13 | 14 | — | GND |
| *Hang-up button* | GPIO22 | 15 | 16 | GPIO23 | *ESP32 EN (optional)* |
| 3V3 | — | 17 | 18 | GPIO24 | Free |
| SPI0 MOSI, Free | GPIO10 | 19 | 20 | — | GND |
| SPI0 MISO, Free | GPIO9 | 21 | 22 | GPIO25 | Free |
| SPI0 SCLK, Free | GPIO11 | 23 | 24 | GPIO8 | SPI0 CE0, Free |
| GND | — | 25 | 26 | GPIO7 | SPI0 CE1, Free |
| ID_SD (HAT EEPROM, do not use) | GPIO0 | 27 | 28 | GPIO1 | ID_SC (HAT EEPROM, do not use) |
| Free | GPIO5 | 29 | 30 | — | GND |
| Free | GPIO6 | 31 | 32 | GPIO12 | Free (PWM0) |
| Free (PWM1) | GPIO13 | 33 | 34 | — | GND |
| Free (PCM FS) | GPIO19 | 35 | 36 | GPIO16 | Free |
| Free | GPIO26 | 37 | 38 | GPIO20 | *Status LED 1* |
| GND | — | 39 | 40 | GPIO21 | *Status LED 2* |

The Pi's GPIO25 (pin 22) and GPIO26 (pin 37) are **not** the ESP32's GPIO25 and GPIO26. The ESP32 pin numbers in §1 are on the ESP32 board.

## 5. Change log

| Date | Change |
|---|---|
| 2026-12-02 | First version: UART to the ESP32 (GPIO14/15 ↔ ESP32 GPIO25/26), reserved HMI buttons and LEDs, full header map. |
