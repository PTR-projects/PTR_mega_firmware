# KPPTR-firmware

Welcome to the KPPTR-firmware repository! This repository contains the firmware for an on-board computer designed to enhance the capabilities of DIY amateur rockets and high-altitude balloons. The computer is powered by the ESP32-S3 SoC (ESP32-C3 on the smallest board), providing the computational power needed during the flight. Both hardware and software were developed by PTR members!

## Project Overview

The firmware is written in C on **ESP-IDF 5.5** with FreeRTOS, built with **[PlatformIO](https://platformio.org/)** (platform `espressif32 @ 6.12.0`, pinned in `platformio.ini`). You do not need to install ESP-IDF yourself: PlatformIO downloads the right toolchain and framework on the first build.

One code base supports several boards. Each board has its own PlatformIO environment, `sdkconfig.<env>` file and pin/feature header in `components/BOARD_cfg/include/boards/`.

## Main features
1. Up to 4 independent igniters with continuity check, each indicated by its own LED. Safety fuse with reset included.
   2 outputs dedicated to parachute release (drogue and main), the others user configurable (e.g. second stage).
2. Improved reliability. Duplicated [IMU](https://en.wikipedia.org/wiki/Inertial_measurement_unit) and onboard magnetometer.
3. Wide range of measured acceleration (1 - 400g).
4. Accurate altitude readings up to 11km with precision barometer.
5. High frequency (100Hz) data probing and logging.
6. Remote access via onboard WiFi access point and web interface.
7. Accurate and reliable position reporting read from multiple [GNSS systems](https://en.wikipedia.org/wiki/Gnss). Built-in antenna.
8. Real time position tracking and access to onboard telemetry over LoRa 433MHz, on separate telemetry and tracker channels, with password-based encryption.
9. 3 extension slots. 1 dedicated to servo or other [S.BUS compatible peripheral](https://www.futabarc.com/sbus/).
10. Detection of rocket flight stages for second stage ignition or parachute deployment.
11. Optional CanSat-rocket mode: CanSat release through S.BUS servos.

Not every board has every feature. See [Supported boards](#supported-boards).

## Supported boards

| PlatformIO env | Board header | MCU / flash | Sensors | Radio & GNSS | Igniters | Log storage | WiFi SSID |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `PTR_mega_v1_0` | `board_ptr_mega_ver_1_rev_0.h` | ESP32-S3, 32 MB | 2× LSM6DSO32, LIS331, MMC5983MA, MS5607 | LoRa SX1262, GNSS | 4 (+4 servo PWM) | internal flash | `PTR-mega-XXXX` |
| `PTR_mega_v0_1` | `board_ptr_mega_ver_0_rev_1.h` | ESP32-S3, 8 MB | LSM6DSO32, LIS331, MMC5983MA, MS5607 | LoRa SX1262, GNSS | 4 (+4 servo PWM) | external SPI NOR flash | `PTR-mega-XXXX` |
| `PTR_mini_v1_0` | `board_ptr_mini_ver_1_rev_0.h` | ESP32-S3, 32 MB | LSM6DSO32, LIS331, MS5607 | – | 3 | internal flash | `PTR-mini-XXXX` |
| `PTR_mini_v0_1` | `board_arecorder_ver_3_rev_0.h` | ESP32-S3, 32 MB | LSM6DSO32, LIS331, MS5607 | – | 3 | internal flash, copied to SD card after landing | `PTR-mini-XXXX` |
| `PTR_micro_v0_1` | `board_ptr_micro_ver_0_rev_1.h` | ESP32-C3 (single core), 4 MB | LSM6DSO32, BMP581 | – | 2 | internal flash | `PTR-micro-XXXX` |

`XXXX` is the last two bytes of the board's MAC address. To add a new board, copy `board_template.h`, add it to the selection chain in `BOARD_cfg.h`, add a PlatformIO environment and `sdkconfig`, and add it to the matrices in both GitHub workflows.

## Software Components

`main/main.c` creates the FreeRTOS tasks (main 100 Hz loop, storage, telemetry, effector, analog, utils, system manager) and wires the components together. Each component lives in `components/<Name>/`:

**Sensors and estimation**
- **Sensors**: Higher-level component that initialises and reads all sensor drivers of the selected board.
- **LSM6DSO32_driver**: One or more LSM6DSO32 accelerometer + gyroscope IMUs (including FIFO).
- **LIS331_driver**: LIS331 family high-g accelerometers.
- **MMC5983MA_driver**: MMC5983MA magnetometer.
- **MS5607_driver** / **BMP581_driver**: Barometric pressure sensors.
- **GNSS_driver**: GNSS receiver over UART, NMEA and u-blox UBX (the UBX parser has host unit tests).
- **AHRS_driver**: Attitude (quaternions), altitude and vertical velocity estimation with a Kalman filter.
- **Analog_driver**: ADC measurements of battery voltage and igniter continuity.

**Flight logic and outputs**
- **FlightStateDetector**: Detects flight phases (pre-flight, boost, second stage, apogee, drogue, main, landing) and handles arming.
- **Effector_driver**: Drives the physical outputs (`EFFECTOR_IGN_1..4`, `EFFECTOR_SERVO_1..4`, `EFFECTOR_SBUS_1..8`) and runs **flight events** (liftoff, burnouts, second stage ignition, apogee, drogue, main, landing, CanSat batches 1–4). Events do nothing by default: outputs are bound to them in `main/effector_config.h` (up to 8 per event, each with an optional delay), which `main.c` applies with `EffectorConfig_apply()`. Don't edit that file by hand: generate it with `tools/effector-config/effector_config_generator.html` (open it in a browser; *Import .h…* loads the current file for editing).
- **IGN_driver**: Drives igniter outputs.
- **Servo_driver**: PWM servo outputs.
- **SBUS_driver**: S.BUS output for servos or other compatible peripherals.
- **Cansat_driver**: CanSat-rocket release logic, enabled by `CFG_CANSAT_ROCKET` in `CONFIG.h`.
- **LED_driver**: Standard and addressable LEDs and the buzzer.
- **SysMgr**: System manager. Collects the health state of every task, drives status/arm LEDs and auto-arming.

**Data, storage and communication**
- **DataManager**: Packs data into flash log frames (`DataPackage_t`) and RF frames, and passes them from the main task to the storage task through a ring buffer. The log schema written at the start of every log is generated from `DataPackage_t` and the `@log` comments on its members (`include/DataPackage.h`); `LogDecoder` turns a log back into CSV. After the schema, every log gets one build info packet (`LogInfo`) with the full git commit, build time and build computer of the firmware that wrote it (layout in `LogInfo.h`); the CSV exports (web UI, SD card) skip it.
- **Storage_driver**: Flight-log storage API over SimpleFS.
- **SimpleFS_driver**: Append-only flight log filesystem (128-byte packets with CRC16) on the internal `storage` partition or on external SPI NOR.
- **SPIFLASH_driver**: External SPI flash backend for SimpleFS on boards that provide `SPI_SLAVE_FLASH_PIN`.
- **SD_driver**: Exports the flight log to an SD card on boards with `SD_ENABLED` (binary copy plus a CSV made with `LogDecoder`).
- **SPI_driver**: Custom API for the shared SPI bus (see `EXTRA_CS.md`).
- **BOARD_cfg** also holds `BuildInfo.h`: git commit, build time and build computer (`BUILD_INFO_GIT_HASH`, `BUILD_INFO_GIT_HASH_FULL`, `BUILD_INFO_DATE`, `BUILD_INFO_HOST`, `BUILD_INFO_VERSION` e.g. `6406ec0-dirty`). `helpers/gen_build_info.py` runs before every `pio run` and writes the uncommitted `include/BuildInfo_gen.h`; the commit is printed at boot, reported in `/status` (`configuration.git_hash`, shown as *Software version* in the web UI) and stored in the flight log.
- **PTR_DataPacket**: LoRa packet format (headers, message types, payloads), sender/target IDs and encryption.
- **TMTC**: Telemetry and telecommand layer. Queues outgoing packets, sends with listen-before-talk, dispatches received packets.
- **LORA_driver**: Configures the LoRa radio and sends/receives packets using **SX126x_driver** (the manufacturer's SX126x library).
- **Preferences**: Settings stored in flash (`/www/preferences.txt`) and editable from the web interface.
- **Wifi_driver**: WiFi access point.
- **Web_driver**: Web interface and HTTP API (status, live data, settings, commands, flight log download).
- **BOARD_cfg**: Board selection and board-specific pin/feature definitions.
- **CONFIG**: Global tunables: main loop rate, LoRa modulation and timing, CanSat mode.

## Getting Started (Windows, Linux, macOS)

1. Install [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html): either the VS Code extension or the CLI (`pip install platformio`).
2. Clone the repository.
3. Build the firmware for your board:
   ```bash
   pio run -e PTR_mega_v1_0
   ```
   The first build downloads the ESP-IDF toolchain and takes a while. Pick the environment from the [Supported boards](#supported-boards) table. Building without `-e` builds every board.

The web interface sources are in `components/Web_driver/www_uncompressed/`. Each `pio run` (build, `upload`, `uploadfs`) minifies them into `components/Web_driver/www/` (the script installs `rcssmin`, `rjsmin` and `htmlmin` with pip if needed), so edit only `www_uncompressed/`.

## Flashing firmware
1. Connect the board with a USB cable. If it does not enter programming mode automatically, hold `boot`, press `rst`, then release `boot`.
2. Flash the firmware:
   ```bash
   pio run -e PTR_mega_v1_0 -t upload
   ```
3. Flash the web interface files (needed on a new board and after changing the web interface):
   ```bash
   pio run -e PTR_mega_v1_0 -t uploadfs
   ```
   **Warning:** this rewrites the `www` partition, which also holds the saved settings (`preferences.txt`), so the board returns to default settings.
4. Open the serial monitor:
   ```bash
   pio device monitor -b 115200
   ```
   The firmware waits 5 seconds after reset before starting, so you can attach the monitor. When everything starts you should see `KP-PTR: Task Main - ready!`.
5. Join the board's WiFi network (`PTR-mega-XXXX`, `PTR-mini-XXXX` or `PTR-micro-XXXX`) with the default password `MeteorPTR` (it can be changed in the settings) and open http://192.168.4.1/. Congrats, you started and verified running firmware \o/

Add `--upload-port <port>` (e.g. `COM5`, `/dev/ttyUSB0`, `/dev/cu.usbmodem21401`) if PlatformIO does not find the board.

## Tests and static analysis

```bash
pio check -e PTR_mega_v1_0                       # cppcheck, same settings as CI
make -C components/GNSS_driver/host_test run     # UBX parser host tests (needs gcc)
pio test -e native                               # host unit tests in test/test_* (needs gcc)
```

## Hardware
### Prototype PCB
Hardware for KPPTR is developed in repository [PTR_tracker_hardware](https://github.com/PTR-projects/PTR_tracker_hardware).

### Development boards
Not all development requires a dedicated PCB. The firmware runs on the standard ESP32-S3 processor, so development boards such as `ESP32-S3-WROOM-1-N16R8` can be used; they flash directly over USB. Use an existing environment as a base and match the flash size: copy one of the `[env:...]` sections in `platformio.ini`, set `board_upload.flash_size = 16MB` and `board_build.partitions = partitions-16mb.csv`, and pick a board header whose pins fit your wiring (or create one from `board_template.h`).

## Continuous integration

GitHub Actions workflow **Firmware CI** (`.github/workflows/main.yml`) builds all five board environments: `PTR_mega_v0_1`, `PTR_mega_v1_0`, `PTR_mini_v0_1`, `PTR_mini_v1_0` and `PTR_micro_v0_1`. It also runs host tests and cppcheck. The single check to require on `main` is the job named **CI**.

A push to a branch starts the run. Open **Actions → Firmware CI** and select the run whose event is **push**. A pull request from this repository shows **Skipped**: the same commit was already built by that push. Pull requests from forks still run. Markdown-only commits do not start the workflow. **Re-run all jobs** repeats a run on the same commit.

| Job | What it checks |
| --- | --- |
| Build | `pio run` for each board. Firmware, bootloader, partition table, and ELF are kept for 30 days. The artifact name includes `git describe --tags --always`. |
| Unit tests | `pio test -e native` when `test/test_*` exists. With no suite, the job passes. |
| cppcheck | `pio check` on project sources for each board. Any warning fails the job. ESP-IDF and packages are not scanned. |

Pushing a tag `firmware_v*` (for example `firmware_v1.0_alpha2`) runs **Release firmware** and, if every check passes, publishes those images as a GitHub Release. That tag does not also start a separate Firmware CI run.

## Contributors

- [bartekM](https://gitlab.com/space.tech)
- [https://gitlab.com/andrewziebinski](https://gitlab.com/andrewziebinski)
- [https://gitlab.com/Bdabrowsky](https://gitlab.com/Bdabrowsky)
- [https://gitlab.com/krecik1](https://gitlab.com/krecik1)
- [https://gitlab.com/US_air_force](https://gitlab.com/US_air_force)
- [https://gitlab.com/karmelek96](https://gitlab.com/karmelek96)
- and many others!

## License

This project is licensed under the [MIT License](LICENSE). You can freely use, modify, and distribute the code in accordance with the terms of the license.

Unless required by applicable law or agreed to in writing, this
software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
CONDITIONS OF ANY KIND, either express or implied.

Thank you for your interest in KPPTR-firmware! If you have any questions or feedback, please don't hesitate to reach out to us. Happy coding and safe flights!
