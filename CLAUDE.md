# CLAUDE.md — KPPTR flight computer firmware

Context for AI assistants working in this repo. Read this before changing code.

## What this is
Firmware for the KPPTR on-board computer for amateur rockets and high-altitude balloons
(PTR). C on **ESP-IDF via PlatformIO**, FreeRTOS, ESP32-S3 (and one ESP32-C3 board).
Hardware lives in a separate repo: PTR-projects/PTR_tracker_hardware.

Features: up to 4 igniter channels with continuity sensing, dual IMU + high-g accel + magnetometer,
barometer, GNSS, 100 Hz logging to flash, flight-state detection (drogue/main/2nd stage), LoRa
telemetry + tracker beacons (encrypted), WiFi AP with web UI, servos / S.BUS, CanSat-rocket mode.

## Build, flash, test
PlatformIO is the real build system (CI uses `platformio==6.2.0`, `espressif32 @ 6.12.0`, which is
**ESP-IDF 5.5** — the sdkconfig headers say so and `main` requires `esp_driver_mcpwm`).

```bash
pio run -e PTR_mega_v1_0                 # build one board
pio run -e PTR_mega_v1_0 -t upload       # flash app
pio run -e PTR_mega_v1_0 -t uploadfs     # flash web UI SPIFFS image (see warning below)
pio device monitor -b 115200
pio check -e PTR_mega_v1_0               # cppcheck exactly as CI runs it
pio test -e native                       # host unit tests (test/test_*, needs gcc)
make -C components/GNSS_driver/host_test run   # only host unit test (UBX parser, gcc + ASan/UBSan)
```
`app_main` sleeps 5 s before init so a serial monitor can attach.

### Board environments (`platformio.ini`)
| env | define → header in `components/BOARD_cfg/include/boards/` | MCU | flash / partitions |
|---|---|---|---|
| PTR_mega_v0_1 | CONFIG_BOARD_PTR_MEGA_VER_0_REV_1 → board_ptr_mega_ver_0_rev_1.h | S3 | 8 MB, ext. SPI NOR for logs |
| PTR_mega_v1_0 | CONFIG_BOARD_PTR_MEGA_VER_1_REV_0 → board_ptr_mega_ver_1_rev_0.h | S3 | 32 MB |
| PTR_mini_v0_1 | **CONFIG_BOARD_ARECORDER_VER_3_REV_0** → board_arecorder_ver_3_rev_0.h (note name mismatch; has SD card) | S3 | 32 MB |
| PTR_mini_v1_0 | CONFIG_BOARD_PTR_MINI_VER_1_REV_0 → board_ptr_mini_ver_1_rev_0.h | S3 | 32 MB |
| PTR_micro_v0_1 | CONFIG_BOARD_PTR_MICRO_VER_0_REV_1 → board_ptr_micro_ver_0_rev_1.h | **C3, single core, FreeRTOS 100 Hz** | 4 MB |
| native | host Unity tests: `test/test_effector` (mega-like board), `test/test_effector_micro` (2 IGN, no servo/S.BUS), `test/test_cansat` (Cansat → events → S.BUS), `test/test_effector_config` + `_micro` (the shipped `main/effector_config.h` applies cleanly on both board types, parachute events fire an armed, pulsed igniter); IDF/driver stubs in `test/stubs`, suites `#include` the component `.c` (one component per file: each has a `static TAG`) | – | – |

Each env has its own committed `sdkconfig.<env>`. All builds also define `CI_BUILD`, `TARGET_ESP`,
`VERSION_TAG` (from env var `VERSION_TAG`; CI sets it to `git describe --tags --always`).
The git commit comes from header-only `components/BOARD_cfg/include/BuildInfo.h` instead: pre-script `components/BOARD_cfg/helpers/gen_build_info.py` (last in `extra_scripts`) writes the gitignored `include/BuildInfo_gen.h` (`BUILD_INFO_GIT_HASH` short, `BUILD_INFO_GIT_HASH_FULL`, `BUILD_INFO_GIT_DIRTY` = tracked files changed, `BUILD_INFO_DATE` ISO 8601 local time, `BUILD_INFO_HOST` computer name; env overrides `BUILD_GIT_HASH`, `SOURCE_DATE_EPOCH`, `BUILD_HOST`). It changes every build (time), so files that include `BuildInfo.h` (main.c, Web_driver_json.c) recompile every build. Missing header → "unknown".
A **change must build on all 5 envs** — they differ in sensors, pin sets, IGN count, LED layout, core count.

### CI (`.github/workflows/`)
`main.yml` "Firmware CI": build matrix (5 envs) + `pio test -e native` (skipped if no `test/test_*`) +
`pio check` (cppcheck `--enable=warning,performance,portability --error-exitcode=1 --inline-suppr`,
so any cppcheck warning fails CI; use `// cppcheck-suppress <id>` sparingly). Required check: job `CI`.
`release.yml`: tag `firmware_v*` → runs CI → publishes GitHub Release with bin/elf per board.
`.gitlab-ci.yml` is a leftover GitLab SAST template.

## Layout
```
main/main.c            all FreeRTOS tasks + app_main (the system wiring lives here)
components/<Name>/     one ESP-IDF component each: <Name>.c, include/<Name>.h, CMakeLists.txt
components/CONFIG/include/CONFIG.h      global tunables (loop rate, LoRa SF/BW/periods, CFG_CANSAT_ROCKET)
components/BOARD_cfg/include/BOARD_cfg.h  global constants + board header selection
partitions-{4,8,16,32}mb.csv           nvs | phy | factory app 1.5 MB | www (SPIFFS) | storage (raw logs)
main/effector_config.h generated effector config + event bindings (EffectorConfig_apply)
tools/effector-config/ effector_config_generator.html - UI that generates main/effector_config.h
tools/log-web-viewer/  standalone HTML viewer for ESP-IDF serial logs
tools/flight-log-viewer/flight-log-viewer.zip  (untracked)
```

## Runtime architecture (main/main.c)
`app_main`: NVS → `Web_storageInit` (mount SPIFFS `www`) → `Preferences_init` → WiFi AP → SysMgr →
`Web_init` → `SPI_init` → `DM_init` → queues → tasks. Every task loops on init until `ESP_OK`,
reporting `SysMgr_checkout(<component>, check_fail/ready)`.

| task | core | prio (MAX-n) | period | job |
|---|---|---|---|---|
| main | 1 (0 on C3) | -1 | 100 Hz (`CONFIG_MAIN_LOOP_FREQUENCY`) | GPS + Sensors → AHRS → FSD → Cansat; pack `DataPackage_t` into DataManager ring buffer; LoRa telemetry every 2 s, tracker offset 500 ms; web live data 1 Hz |
| effector | 0 | -2 | 20 ms | IGN/Servo/SBUS init, `Effector_init()` (type defaults, no event actions), `EffectorConfig_apply()` (main/effector_config.h: output config + event bindings), `Effector_srv()` (delayed event actions, igniter pulse end) |
| storage | 0 | -3 | ≥2 ticks | drains ring buffer to SimpleFS **only while BOOST ≤ state < SHUTDOWN**; on SHUTDOWN exports to SD (if `SD_ENABLED`) then erases |
| telemetry | 0 | -4 | tight loop | `LORA_init`, `TMTC_process()` (RX dispatch + TX with listen-before-talk) |
| sysmgr | 0 | -10 | 10 Hz | health aggregation → status/arm LEDs, web status, **auto-arming** (Preferences, 30–300 s after all-ready), buzzer on state change |
| utils | 0 | -13 | 10 ms | LEDs/buzzer, pushes live data to web, GNSS checkout |
| analog | 0 | -20 | 100 ms | Vbat + igniter continuity ADC → queue to main, IGN/BAT LEDs |

Inter-task: `queue_AnalogToMain`, `queue_MainToWeb` (length 1, overwrite), DataManager pointer ring
buffer (`DA_MAIN_QUEUE_SIZE 100`) between main and storage. Main-loop functions are `IRAM_ATTR`.

## Components cheat-sheet
- **Sensors** aggregates drivers: LSM6DSO32 (IMU, ×N), LIS331 (high-g), MMC5983MA (mag), MS5607 or BMP581 (baro). Counts/CS pins come from board header (`*_COUNT`, `SPI_SLAVE_*_PINS`). Shared bus via **SPI_driver** (see `EXTRA_CS.md`).
- **GNSS_driver**: NMEA + u-blox UBX (`ubx_parser.c` is host-testable, keep it IDF-free).
- **AHRS_driver**: quaternion attitude + Kalman altitude/ascent (`KF_AltitudeAscent.c`).
- **FlightStateDetector**: `flightstate_t` STARTUP → PREFLIGHT → BOOST → (2nd stage states) → FREEFLIGHT → FREEFALL → DRAGCHUTE_FALL → MAINSHUTE_FALL → LANDING … SHUTDOWN. Enum **order matters** (code compares with `<`/`>=`). Settings from Preferences (main/drogue alt, rail height, tilt, staging).
- **Effector_driver**: effector IDs are **physical outputs** (`effector_ids.h`): `EFFECTOR_IGN_1..4` → `IGN_set(n-1)`, `EFFECTOR_SERVO_1..4` → `Servo_driveSinglePWM(n)`, `EFFECTOR_SBUS_1..8` → `SBUS_setChannel(n-1)`; `Effector_isAvailable()` per board (`IGN_NUM`, `BOARD_SERVO_PWM_NUM`, `UART_EXT_*`). Type defaults (igniter: 1/0, arming, 100 ms pulse; servo: 100/0, arming, stays on), changed with `Effector_configure()`. **Flight events** (`EFFECTOR_EVENT_LIFTOFF, BURNOUT_1, IGNITION_2, BURNOUT_2, APOGEE, DROGUE_DEPLOY, MAIN_DEPLOY, LANDING` from FSD; `CANSAT_BATCH_1..4` from Cansat_driver): up to 8 actions each (activate / deactivate / set value, per-action delay 0–60 s in 10 ms steps), **no actions by default** — all output configuration and event bindings live in **`main/effector_config.h`**, generated by **`tools/effector-config/effector_config_generator.html`** (single-file offline page: outputs table, event bindings, checks, board guards, *Import .h…* to re-edit; tool data is embedded as JSON at the end of the header). `main.c` calls `EffectorConfig_apply()` in the effector task after `Effector_init()`; it uses `Effector_configure()` / `Effector_bindEvent(event, effector, delay_ms, act, value)` (appends, max 8, runs in bind order) and returns ESP_FAIL if anything was rejected. Don't hand-edit the header — regenerate it. `Effector_eventClear()` removes bindings; `Effector_eventReset()` undoes an event (deactivates its bound outputs, cancels its pending actions). Current config: IGNITION_2→IGN3, DROGUE_DEPLOY→IGN1, MAIN_DEPLOY→IGN2, CANSAT_BATCH_n→SBUS_(n+1) (ignore_arm, stays on; only with `CFG_CANSAT_ROCKET`); board guards (`IGN_NUM >= n`, `BOARD_SERVO_PWM_NUM >= n`, `UART_EXT_*`) leave out outputs a board lacks, so PTR-micro skips IGN3 and S.BUS cleanly. `Effector_eventTrigger()` runs no-delay actions in the caller; delayed ones run from `Effector_srv()` (≤20 ms late); re-trigger keeps a pending action's due time; arming checked when an action runs; disarming cancels pending actions. FSD never names an effector: `FSD_triggerTransitionEvents()` maps state transitions to events at the end of `FSD_detect()` (drogue failure → DROGUE_DEPLOY again + MAIN_DEPLOY). Shared state is guarded by a `portMUX` spinlock (main task core 1 + effector task core 0); no driver calls or logging inside it.
- **IGN_driver**, **Servo_driver** (MCPWM), **SBUS_driver**, **Analog_driver** (ADC oneshot), **LED_driver** (WS2812 + buzzer).
- **Cansat_driver**: CanSat-release logic, compiled in when `CFG_CANSAT_ROCKET` — which is currently **defined in CONFIG.h** (on by default). `CANSAT_BATCH_COUNT` (4) batches, each released by triggering `EFFECTOR_EVENT_CANSAT_BATCH_n` (manual close = `Effector_eventReset`); Cansat names no outputs. `main/effector_config.h` binds them to `EFFECTOR_SBUS_2..5` (S.BUS driver indices 1–4, temporary until the S.BUS rework; configured with `ignore_arm`, stays open). Batches 0.5 s apart, last one 1 s before apogee estimated as `ascent_rate/g`; runs only after BOOST. Armed/disarmed by `Cansat_updateArm()` in the main task, following FSD arming (manual or auto). When FSD enters FREEFALL, any batch not yet open is released at once (one loop before the drogue fires). Adding a batch needs a `CANSAT_DEPLOY_BATCHn` state (static_asserts check this) and an `EFFECTOR_EVENT_CANSAT_BATCH_n` event (static_assert checks this), added to the generator page (`EVENTS` list) and bound in `main/effector_config.h`.
- **DataManager**: builds `DataPackage_t` (flash log, packed), `kppacket_t` RF telemetry and tracker packets. `DataPackage_t` lives in `include/DataPackage.h`; every member ends with a standard comment `/*!< @log name=<column> unit=<unit> mul=<n> offset=<n>  Description. */` (or `@nolog  Description.`). `helpers/gen_log_schema.py` (PlatformIO pre-script, also `--check` in CI) generates `LogFields.inc` from it; **LogSchema** builds the self-describing log header from that table. **LogDecoder** turns schema frames + samples back into CSV (used by SD_driver; samples before a complete schema are skipped, the .bin export keeps them). **LogInfo** builds the build info frame written once per session right after the schema frames (storage task in `main.c`): same preamble 0xAA56, magic `'PTI1'` (`LOG_INFO_MAGIC`) instead of `'PTL1'`, then version, flags (bit0 dirty), full `git_hash[40]`, `build_date[25]`, `build_host[32]` — 103 B, one SimpleFS packet; byte offsets in `LogInfo.h`. Schema-only decoders skip it by magic, so old web UIs still decode new logs; the CSV decoders (web UI, SD_driver via LogDecoder) ignore it; the web UI only displays the running firmware's hash from `/status`. Host test `test/test_loginfo` pins the layout.
- **PTR_DataPacket**: LoRa frame format (`kppacket_header_t`, `msg_type_e`, payload structs), sender/target IDs, encryption. Only `encryption.c` (XXTEA-keystream based) is compiled; `encryption_chacha.c` is not in CMakeLists.
- **LORA_driver** (SX1262 via vendor **SX126x_driver**) + **TMTC** (queue + LBT TX, RX dispatch, separate telemetry vs tracker frequency/modulation via `lora_phy_t`).
- **Storage_driver** → **SimpleFS_driver** (append-only 128 B packets with CRC16 on `storage` partition or **SPIFLASH_driver** ext NOR when `SFS_USE_SPI_FLASH`) ; **SD_driver** for boards with SD.
- **Preferences**: config stored as text at `/www/preferences.txt` on the SPIFFS partition; LoRa key = first 8 bytes of SHA-256 of a ≥8-char password (ground station uses same rule), else factory key 12345.
- **SysMgr**: component checkout table (`sysmgr_checkout_component_t`) + arm state. Adding a task ⇒ add a checkout entry and update `table[9]` size and `Web_status_updateSysMgr`.
- **BuildInfo.h** (in BOARD_cfg): `BUILD_INFO_GIT_HASH`, `BUILD_INFO_GIT_HASH_FULL`, `BUILD_INFO_GIT_DIRTY`, `BUILD_INFO_DATE`, `BUILD_INFO_HOST`, `BUILD_INFO_VERSION` (`"6406ec0"` / `"6406ec0-dirty"`); logged at boot, `/status` → `configuration.git_hash` (web UI *Software version*; the numeric `software_version` is still always 0).
- **Wifi_driver** / **Web_driver**: AP (`CONFIG_ESP_WIFI_SSID` per board, password `MeteorPTR`, http://192.168.4.1). HTTP endpoints: `/` `/status` `/live` `/pref` (GET), `/cmd` `/config` (POST JSON), `/upload/*`, `/delete/*`, `/*` file download incl. `meas.bin` (flight log stream). `/cmd` commands: `ign_set`, `config_default`, `arm`, `disarm` (master key `CONFIG_KPPTR_MASTERKEY` = 2137).

## Rules / gotchas
1. **Web UI sources:** edit `components/Web_driver/www_uncompressed/`. `www/` is **generated** by `helpers/minify_www.py`, run automatically as a PlatformIO pre-script (`extra_scripts` in `platformio.ini`) at the start of every `pio run`; never hand-edit `www/`.
2. **`uploadfs` rewrites the `www` SPIFFS partition, which also holds `preferences.txt`** → device config resets to defaults.
3. **`DataPackage_t` is a binary log format.** Edit only the struct and its `@log` comments in `DataPackage.h`; the schema table (`components/DataManager/LogFields.inc`) is generated, never hand-edited, and must be committed. Every log starts with that schema, so the web UI and SD decoders need no change. A layout change still changes the format: update the expected blob length/CRC in `test/test_logschema` and `EXPECT_HEADER`/`EXPECT_LINE` in `test/test_logdecoder`, and tell ground-side tool owners. Logs with no schema (very old firmware) are not decoded to CSV, only downloaded as `meas.bin`. SimpleFS packet = 128 B (6 B header + 122 B payload + CRC16 at 126).
4. **RF packet structs (`PTR_DataPacket.h`) are a wire protocol shared with the ground station** — keep packed layouts, units and scaling (`_100`, `_10`, 1e-7 deg) stable; bump `msg_ver` or add a new `msg_type` instead of silently changing.
5. **Board-specific code is gated by macros from the board header** (`#if defined(RF_BUSY_PIN) && defined(RF_RST_PIN) && defined(SPI_SLAVE_SX1262_PIN)`, `GNSS_UART`, `BOARD_SERVO_PWM_NUM`, `SD_ENABLED`, `LED_POS_* = -1` for absent LEDs). New features must compile out cleanly on boards without the hardware. New board ⇒ copy `board_template.h`, add to `BOARD_cfg.h` chain, env in `platformio.ini`, sdkconfig, CI matrices in both workflow files.
6. Safety-critical paths: arming, igniter/effector firing, FSD transitions. Don't change thresholds, timings or arming logic incidentally; call it out explicitly in the PR.
7. Main loop is 100 Hz hard real-time on core 1: no blocking calls, logging spam, or heap allocation there. Raising rate >100 Hz needs MS5607 oversampling changes (see CONFIG.h).
8. API style: `esp_err_t Module_verbNoun(...)`, module prefix = component name (`DM_`, `FSD_`, `SysMgr_`, `TMTC_`, `GPS_`), `static const char *TAG`, `ESP_LOG*`. New component = new dir with `idf_component_register(... INCLUDE_DIRS "include" PRIV_REQUIRES ...)`.
9. Formatting: `.clang-format` exists (LLVM-based, 120 cols, 4-space indent) but most existing code uses **tabs**. Match the surrounding file; don't reformat whole files in feature changes.
10. Comments are mostly English with occasional Polish. Keep README.md (boards table, component list, CI section) in sync when adding boards or components.
11. **S.BUS frames are never transmitted**: `SBUS_update()` exists but nothing calls it, so `SBUS_setChannel()` only changes memory (S.BUS rework pending: closed positions before the first frame, send right after release commands).
12. The web `ign_set` test command calls `IGN_set()` directly — it bypasses Effector_driver, events and arming (kept on purpose for now).

## Branches
`main` (protected, PRs from `main_experimental`), feature branches e.g. `LORA_encryption`, `gnss-ublox-ubx`, `log_format_rework`, `sensors_selfcheck`. Firmware release tags: `firmware_v*`.
