# HX711 Weighing Scale Driver for ESP32-C3

An ESP-IDF application for reading a load cell through an HX711 24-bit ADC. The project provides a serial-command interface for taring, calibration, NVS storage of the calibration factor, and repeated weight measurements.

## Features

- ESP32-C3 target (RISC-V)
- HX711 communication through the ESP-IDF SPI peripheral
- 24-bit sign-extended raw ADC readings
- Taring and known-weight calibration
- Calibration factor stored in NVS
- Automatic tare after the calibration is loaded at startup
- Averaged measurements with 10 samples
- Serial commands for measurement, tare, calibration, and help
- 30-second startup warm-up/stabilization period

## Project Structure

```text
hx711_driver/
├── CMakeLists.txt
├── sdkconfig
├── main/
│   ├── CMakeLists.txt
│   ├── main.c          # Application and serial command interface
│   ├── Inc/hx711.h     # Public HX711 driver API
│   └── Src/hx711.c     # HX711 GPIO, SPI, tare, and calibration logic
└── build/              # ESP-IDF build output
```

## Requirements

- ESP-IDF 5.x or a compatible ESP-IDF release
- ESP32-C3 board
- HX711 load-cell amplifier module
- 4-wire or 6-wire load cell
- USB cable for flashing and serial monitoring
- A known calibration weight

## Hardware Connections

The application currently initializes the HX711 with:

| HX711 pin | ESP32-C3 GPIO | Function |
|---|---:|---|
| SCK / PD_SCK | GPIO 0 | Clock |
| DOUT / DT | GPIO 1 | Data |
| VCC | 2.2–5.5 V supply | Module power |
| GND | GND | Ground |

The load cell usually connects to the HX711 as follows:

| Load-cell wire | HX711 pin |
|---|---|
| E+ / Red | E+ |
| E- / Black | E- |
| A+ / White or Green | A+ |
| A- / Green or White | A- |

Wire colors can vary between load cells. Verify the load-cell datasheet or use the manufacturer's documented color code. Keep the HX711 away from motor, relay, switching-supply, and RF noise sources.

> Ensure that HX711 VCC/GND and the ESP32-C3 GND are connected. Do not power the HX711 at 5 V if it is connected to 3.3-V logic unless the board has suitable level handling. GPIO 0 and GPIO 1 are fixed by the current `hx711_init(0, 1)` call.

## Build and Flash

From the project directory:

```bash
idf.py set-target esp32c3
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

The serial port may be `/dev/ttyACM0` or another device. To clear the NVS calibration and flash the application:

```bash
idf.py -p /dev/ttyUSB0 erase-flash
idf.py -p /dev/ttyUSB0 flash monitor
```

Exit the serial monitor with `Ctrl+]`.

## Usage

After initialization, the application waits 30 seconds for the load cell and ADC to stabilize. It then checks NVS for a saved calibration factor.

### First Startup

When no valid calibration is found, the serial interface prompts:

```text
Calibration is required.
Type 'calibrate' to start calibration.
```

Type `calibrate` and follow the prompts:

1. Remove all weight from the platform.
2. Enter `tare`.
3. Place a known weight on the platform.
4. Enter the known weight in grams when prompted.
5. Wait for confirmation that the calibration was saved to NVS.

Example:

```text
Enter the known weight in grams: 100
```

### Later Startup

On later starts, the application loads the saved factor from NVS, performs a fresh tare, and opens the command prompt automatically.

### Commands

| Command | Description |
|---|---|
| `measure` | Wait 3 seconds, average 10 raw samples, and print grams |
| `tare` | Reset the zero offset with the platform empty |
| `calibrate` | Run tare and known-weight calibration again |
| `help` | Show the command list |

Example session:

```text
===== HX711 WEIGHING SYSTEM =====
measure   - Measure weight
tare      - Reset zero offset
calibrate - Recalibrate and save to NVS
help      - Display available commands
=================================

> measure
Measuring weight...
Weight: 100.25 g
```

## How It Works

The driver averages 50 ADC samples for tare and calibration, discarding 5 initial samples. Normal measurements average 10 consecutive readings sampled 200 ms apart. The conversion is:

```text
weight (g) = (raw_average - tare_offset) / calibration_factor
```

The calibration factor is calculated from the loaded average and known weight:

```text
calibration_factor = (loaded_average - tare_offset) / known_weight
```

The factor is saved in the `hx711` NVS namespace under the `cal_factor` blob key.

## Driver API

Public functions are declared in `main/Inc/hx711.h`:

- `hx711_init(sck_pin, data_pin)` — initialize GPIO and SPI
- `hx711_wait_ready(timeout_ms)` — wait for a conversion
- `hx711_read_raw(raw_data)` — read one signed 24-bit ADC value
- `hx711_tare()` — calculate and store the zero offset
- `hx711_calibrate(known_weight_g)` — calculate the calibration factor
- `hx711_convert_to_grams(raw_value, weight_g)` — convert raw ADC data to grams
- `hx711_save_calibration()` — save the factor to NVS
- `hx711_load_calibration()` — restore the factor from NVS
- `hx711_ready()` — report whether the HX711 is ready
- `hx711_power_down()` / `hx711_power_up()` — declared public operations
- `hx711_deinit()` — declared public cleanup operation

> `hx711_set_gain`, `hx711_power_down`, `hx711_power_up`, and `hx711_deinit` are present in the header but are not implemented in the current source file.

## Troubleshooting

- **No calibration found:** Run `calibrate` from the serial prompt.
- **Weight is wrong or unstable:** Verify wiring, use a valid known weight, place it centrally, and perform calibration again.
- **Data-ready timeout:** Check DOUT, SCK, ground, and power connections. Confirm GPIO 1 is connected to DOUT and GPIO 0 to SCK.
- **No serial prompt:** Check the baud settings and serial device, reset the board, and run `idf.py monitor`.
- **Negative or drifting readings:** Remove all load, run `tare`, check for side loads, and confirm the calibration factor.
- **Setup or build errors:** Re-run `idf.py fullclean` and `idf.py build`; confirm `$IDF_PATH` is set and ESP-IDF is activated.

## Cleaning

```bash
idf.py fullclean
```