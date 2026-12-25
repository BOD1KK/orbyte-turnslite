<div align="center">

<p align="right">
  <strong>English</strong> | <a href="README.ru.md">Русский</a>
</p>

# ORBYTE TURNSTILE — Demo Stand (Rev 2.0 DEMO)

[![MCU: ESP32-C6](https://img.shields.io/badge/MCU-ESP32--C6_SuperMini-E7352C?style=for-the-badge&logo=espressif&logoColor=white)](https://www.espressif.com/en/products/socs/esp32-c6)
[![RTOS: FreeRTOS](https://img.shields.io/badge/RTOS-FreeRTOS-2D3748?style=for-the-badge)](https://www.freertos.org/)
[![Bus: RS-485](https://img.shields.io/badge/Bus-RS--485_(MAX485)-475569?style=for-the-badge)](https://en.wikipedia.org/wiki/RS-485)
[![RFID: RC-522](https://img.shields.io/badge/RFID-MFRC522_(SPI)-0284C7?style=for-the-badge)](https://www.nxp.com/products/rfid-nfc/mifare-hf/mifare-classic/standard-performance-mifare-and-ntag-frontend:MFRC522)
[![Framework: Arduino](https://img.shields.io/badge/Framework-Arduino_(ESP32)-00979D?style=for-the-badge&logo=arduino&logoColor=white)](https://www.arduino.cc/)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg?style=for-the-badge)](LICENSE)

[Schematics and Hardware](#schematics-and-hardware-overview) •
[Hardware](#hardware) •
[Pinout and Connectors](#pinout-and-connectors) •
[Firmware Architecture and Protocol](#firmware-architecture-and-protocol) •
[Plain-English Walkthrough](#how-it-works-in-plain-english) •
[Build and Flash](#building-and-flashing) •
[Wiring and Power](#wiring-and-power-guidelines) •
[Project Components](#project-components) •
[License](#license)


</div>

---

> **Orbyte Turnstile (Demo Stand, Rev 2.0 DEMO)** is a hardware/software controller for the turnstile demo stand in the **Orbyte System** PACS. Built on an `ESP32-C6 SuperMini` running **FreeRTOS**, it operates as a reader/actuator node on the `RS-485` bus (`device_id = 0x01`, `Binary RS485` protocol, `103` bytes), managing an `RC-522` RFID module, an `HC-SR04` ultrasonic presence sensor, a Hall effect sensor, a 12 V solenoid lock, a manual override button, a buzzer, and a `24`-LED addressable strip.

---

## Schematics and Hardware Overview

<p align="center">
  <img src="docs/main.jpg" width="48%" alt="Orbyte Turnstile Demo Rev 2.0 — main board schematic" />
  <img src="docs/sub.jpg" width="48%" alt="Orbyte Turnstile Demo Rev 2.0 — RFID+sensor and power sub-board schematics" />
</p>
<p align="center">
  <em>KiCad schematics, sheets 1/2 and 2/2</em>
</p>

---

## Hardware

The stand is divided into **three functional blocks** (two schematic sheets): the main controller board, the remote RFID and presence-sensor sub-board, and the power and lock-driver sub-board.

### Key Specifications

| Parameter | Value |
| :--- | :--- |
| **Controller** | `ESP32-C6 SuperMini` (`U1`) |
| **RS-485 Transceiver** | `MAX485` (`+5V`), half-duplex, `UART` (`GPIO16/17`, `230400 baud 8N1`), `DE/~RE` direction on `GPIO0` |
| **RFID Reader** | `RC-522` (`U4`), `SPI` interface (`3.3 V`), software reset (`RST` pulled up to `+3.3V` via `R13 = 10 kΩ`) |
| **Presence Sensor** | Ultrasonic `HC-SR04` (`U5`, `+5V` supply), `ECHO` voltage divider `1 kΩ / 2 kΩ` (`R11` / `R10`) → `~3.33 V` |
| **Position Sensor** | Hall effect sensor (`J1`, `+5V` supply), falling-edge interrupt (`FALLING`) on `GPIO3` with internal pull-up |
| **Actuator** | `12 V` solenoid lock (`J12`), low-side switching via N-channel MOSFET `Q2` with flyback diode `D6 (1N4007)` |
| **Indicators & Control** | ARGB strip (`24` LEDs, `NEO_GRB + NEO_KHZ800`), buzzer `BZ1` (`R1 = 270 Ω`), `OPEN_BTN` button (`J5`, `R4 = 2 kΩ`) |
| **Power Subsystem** | `5 V USB Type-C` input via boost module (`MT3602` on schematic → `+12 V`), filter caps `C3 = 1000 µF 25 V` / `C4 = 1000 µF 16 V`, Schottky diode `D5 (SS14)` on the `+5 V` rail |

### Hardware Block Diagram

```mermaid
flowchart LR
    subgraph PWR ["Power Sub-board"]
        BOOST["Boost Module<br/>5V USB-C -> 12V<br/>(C4 1000uF / C3 1000uF)"]
        D5["D5 (SS14)<br/>+5V Out (J10)"]
        MOS["Q2 (NMOS)<br/>R16 120R / R17 10k<br/>+ D6 (1N4007)"]
        SOL["Solenoid 12V<br/>(J12)"]
        BOOST --> D5
        BOOST -->|"+12V"| MOS
        BOOST -->|"+12V"| SOL
        MOS --- SOL
    end

    subgraph MAIN ["Main Board"]
        MCU["ESP32-C6 SuperMini<br/>(FreeRTOS)"]
        RS["MAX485 (+5V)<br/>R5 1k / R8 2k divider"]
        BZ["Buzzer BZ1<br/>R1 270R"]
        BTN["Button (J5)<br/>R4 2k"]
        HALL["Hall Sensor<br/>(J1, +5V)"]
        ARGB["ARGB 24 LED<br/>(J4, +5V)"]
        BUS["RS-485 Bus<br/>(A, B, GND)"]
        MCU <-->|"UART 230400 + DIR"| RS
        RS <--> BUS
        MCU --> BZ
        BTN --> MCU
        HALL --> MCU
        MCU --> ARGB
    end

    subgraph SUB ["Sub-board RFID + Sensor"]
        LDO["U6 (AMS1117)<br/>R3 120R / R12 200R"]
        RC["RC-522 (+3.3V)<br/>R13 10k on RST"]
        SR["HC-SR04 (+5V)<br/>R11 1k (ECHO)"]
        LDO -->|"+3.3V"| RC
    end

    D5 -->|"+5V (J6)"| MAIN
    MCU -->|"SOLENOID (J3 -> J11)"| MOS
    MCU <-->|"SPI + TRIG/ECHO (J2)"| SUB
```

### Key Passive & Support Components (Rev 2.0 DEMO Schematics)

| Board | Components | Function |
| :--- | :--- | :--- |
| **Main board** | `R5 (1 kΩ)`, `R8 (2 kΩ)` | `5 V → ~3.33 V` level divider on `MAX485 RO → RXD0 (GPIO17)` |
| **Main board** | `R6 (1 kΩ)`, `R7 (2 kΩ)` | Series resistor on `DI` and pull-down to `GND` on `TXD0 (GPIO16)` |
| **Main board** | `R10 (2 kΩ)` | Lower leg of the `HC-SR04 ECHO` divider (paired with `R11 = 1 kΩ` on the sub-board) |
| **Main board** | `R1 (270 Ω)`, `R4 (2 kΩ)` | Current-limiting resistor for buzzer `BZ1` and series resistor for `OPEN_BTN` |
| **Sub board RFID + sensor** | `U6 (AMS1117)`, `R3 (120 Ω)`, `R12 (200 Ω)` | `3.3 V` regulator for `RC-522` *(see note below)* |
| **Sub board RFID + sensor** | `R13 (10 kΩ)`, `R11 (1 kΩ)` | `RC-522 RST` pull-up to `+3.3V` and upper leg of the `HC-SR04 ECHO` divider |
| **Power sub board** | `C4 (1000 µF 16 V)`, `C3 (1000 µF 25 V)` | Bulk smoothing capacitors on the `+5V` and `+12V` rails |
| **Power sub board** | `D5 (SS14)`, `D6 (1N4007)`, `D4 + R15 (2 kΩ)` | Reverse-current protection on `+5V`, solenoid flyback diode, and `+12V` indicator |
| **Power sub board** | `Q2 (Q_NMOS_GDS)`, `R16 (120 Ω)`, `R17 (10 kΩ)` | Low-side solenoid switch, gate resistor, and gate pull-down to `GND` |

### Schematic Notes (Rev 2.0 DEMO)

- **`U1` power pin (`3V3` ↔ `+5V`) on the schematic:** on the `ESP32-C6-SUPERMINI` symbol, pin `3` is labeled `3V3`, yet wired to the **`+5V`** rail. Because the symbol lacks a 5 V input, connect `+5V` to `5V` during assembly — ***NOT TO 3.3***.
- **Ribbon header `J2`:** sheet 2 (`sub-boards-schemes.png`) shows the 8-pin `J2` connector linking to the `RFID + sensor` sub-board, while its mating header on sheet 1 (`main-board-scheme.png`) is not drawn (`MOSI`, `SCK`, `CS RC-522`, `TRIG`, `MISO`, and `ECHO` appear only as net labels on `U1`).
- **Mating connectors `J3 ↔ J11` and common ground:** on the main board, `SOLENOID` is routed to pin `2` of `J3`, whereas on the power sub-board schematic the control input arrives at `J11` (`Conn_01x03_Socket`). Before wiring, double-check pin alignment and ensure a reliable common `GND` between boards (without a shared ground, the MOSFET will not switch properly).
- **Hall sensor (`J1`, `+5V` supply) and `GPIO3`:** `GPIO3` relies solely on the internal `INPUT_PULLUP` (`3.3 V`). An open-collector sensor (such as an `A3144` in a `TO-92` package) is recommended: with no magnetic field present, `GPIO3` reads logic `1`; when triggered by a magnet, the sensor pulls it to `GND`, producing logic `0`.
- **`ESP32-C6` strapping pins:** `ARGB_LED` is connected to `GPIO8` (a boot-strapping pin) and `SPI_MOSI` to `GPIO5`. In normal operation, the high-impedance input of the LED strip does not usually interfere with booting, but keep this in mind during board revisions (in particular, do not pull `GPIO8` externally to `GND` together with `GPIO9`).

---

## Pinout and Connectors

### `ESP32-C6 SuperMini` (`U1`) Pin Map

| Subsystem | Signal / Constant | GPIO | `U1` Pin | Mode / Notes |
| :--- | :--- | :---: | :---: | :--- |
| **RS-485 (`MAX485`)** | `RS485_TX_PIN` (`TXD0` / `TTL DI`) | `GPIO16` | `31` | `Serial1` TX (`230400 8N1`), via `R6 (1 kΩ)` → `DI`, pull-down `R7 (2 kΩ)` |
| **RS-485 (`MAX485`)** | `RS485_RX_PIN` (`RXD0`) | `GPIO17` | `30` | `Serial1` RX (`8192`-byte buffer), `R5 (1 kΩ)` / `R8 (2 kΩ)` divider from `RO` |
| **RS-485 (`MAX485`)** | `RS485_DIR_PIN` (`TTL DIR`) | `GPIO0` | `12` | `OUTPUT` (`HIGH` — TX, `LOW` — RX), wired to `~RE` and `DE` |
| **RFID (`RC-522`)** | `SPI_MOSI_PIN` (`MOSI`) | `GPIO5` | `10` | `SPI` MOSI |
| **RFID (`RC-522`)** | `SPI_MISO_PIN` (`MISO`) | `GPIO19` | `25` | `SPI` MISO |
| **RFID (`RC-522`)** | `SPI_SCK_PIN` (`SCK`) | `GPIO6` | `15` | `SPI` SCK |
| **RFID (`RC-522`)** | `RFID_CS_PIN` (`CS RC-522`) | `GPIO7` | `16` | `SPI` CS/SS (software `RST`, `MFRC522::UNUSED_PIN`) |
| **Hall Sensor** | `HALL_SENSOR_PIN` (`holo`) | `GPIO3` | `6` | `INPUT_PULLUP`, `FALLING` interrupt (`isr_hall`) |
| **Ultrasonic (`HC-SR04`)** | `HCSR04_TRIG_PIN` (`TRIG`) | `GPIO18` | `24` | `OUTPUT` (`10 µs` pulse) |
| **Ultrasonic (`HC-SR04`)** | `HCSR04_ECHO_PIN` (`ECHO`) | `GPIO1` | `13` | `INPUT`, `R11 (1 kΩ)` / `R10 (2 kΩ)` divider |
| **Lock** | `SOLENOID_PIN` (`SOLENOID`) | `GPIO14` | `19` | `OUTPUT` (`LOW` by default), drives `Q2` gate |
| **Buzzer** | `BUZZER_PIN` (`BZ1`) | `GPIO2` | `5` | `OUTPUT`, via `R1 (270 Ω)` to `GND` |
| **LED Strip** | `ARGB_PIN` (`ARGB_LED`) | `GPIO8` | `22` | `24` LEDs (`NEO_GRB + NEO_KHZ800`, `brightness = 255`) |
| **Button** | `OPEN_BTN_PIN` (`OPEN_BTN`) | `GPIO20` | `26` | `INPUT_PULLUP`, active `LOW` (via `R4 = 2 kΩ` to `GND`) |

### Board Connectors

| Board | Connector | Type | Pin Assignment |
| :--- | :---: | :--- | :--- |
| **Main board** | `J1` | `Conn_01x03` | Hall sensor: `1` — `GND`, `2` — `+5V`, `3` — `holo` |
| **Main board** | `J3` | `Conn_01x03` | Solenoid control output: `2` — `SOLENOID` (`1`, `3` unused) |
| **Main board** | `J4` | `Conn_01x03` | ARGB strip: `1` — `GND`, `2` — `ARGB_LED`, `3` — `+5V` |
| **Main board** | `J5` | `Conn_01x02` | Control button: `1` — `GND`, `2` — `OPEN_BTN` (via `R4 = 2 kΩ`) |
| **Main board** | `J6` | `Conn_01x02` | Board power input: `1` — `+5V`, `2` — `GND` |
| **Sub board RFID+sensor** | `J2` | `Conn_01x08` | `1` `SCK`, `2` `CS RC-522`, `3` `MOSI`, `4` `MISO`, `5` `TRIG`, `6` `ECHO`, `7` `GND`, `8` `5V` |
| **Power sub board** | `J10` | `Conn_01x02` | `+5V` output (after `D5 SS14`) to main board (`J6`): `1` — `+5V`, `2` — `GND` |
| **Power sub board** | `J11` | `Conn_01x03` | `Q2` gate control input (from `J3`) |
| **Power sub board** | `J12` | `Conn_01x02` | `12 V` solenoid connection: `1` — `+12V`, `2` — `Q2` drain |

---

## Firmware Architecture and Protocol

The firmware is written in C++ using the **Arduino (ESP32-C6)** framework with **FreeRTOS** multitasking. `setup()` initializes peripherals, plays the startup sequence (`~1.23 s`), creates the queues, and spawns 4 independent tasks, after which the default `loop()` task deletes itself (`vTaskDelete(NULL)`).

### FreeRTOS Tasks and Queues

| Task | Stack | Priority | Cycle Period | Responsibility |
| :--- | :---: | :---: | :---: | :--- |
| **`Task_RS485`** | `4096` | `3` *(highest)* | `10 ms` | Receives `Serial1` (`230400 baud`, `8192`-byte buffer) with byte-by-byte sync on `0xAA`, verifies `CRC-16/Modbus`, answers `CMD_POLL` from `txEventQueue`, forwards commands to `uartQueue` |
| **`Task_Hardware`** | `4096` | `2` | `20 ms` | Handles `OPEN_BTN`, commands from `uartQueue`, passage finite-state machine, `HC-SR04` and Hall sensor reads, and `SOLENOID_PIN` control |
| **`Task_LED`** | `4096` | `2` | `20 ms` | Drives the 24-LED ARGB animation according to `currentState` |
| **`Task_RFID`** | `4096` | `1` *(lowest)* | `50 ms` | Reads `RC-522` cards (only in `STATE_IDLE` / `STATE_SCANNING_COOLDOWN`), UID debounce (`2500 ms`), beep feedback (`60 ms`), auto-reinit every `10 s` if `VersionReg` fails |

- **`uartQueue`:** queue of depth **`5`** (`uint8_t`) — incoming commands from `Task_RS485` to `Task_Hardware`.
- **`txEventQueue`:** FIFO queue of depth **`10`** (`struct TxEvent`: `command`, `payload_len`, `payload[64]`) — outgoing events from `Task_Hardware` / `Task_RFID` to `Task_RS485`.

### Finite-State Machine and Passage Logic

```mermaid
flowchart TD
    START(["Boot: setup()<br/>Buzzer 150 ms + R/G/B sweep"]) --> IDLE

    IDLE["STATE_IDLE<br/>LED: blue breathing<br/>RFID: active | HC-SR04: polling"]
    COOL["STATE_SCANNING_COOLDOWN (5 s)<br/>LED: yellow scanner + blue background<br/>RFID: active"]
    AUTH["STATE_AUTHORIZED (up to 2 s)<br/>SOLENOID = HIGH<br/>LED: green bar 0->24->0"]
    CLOSE["STATE_CLOSING<br/>SOLENOID = LOW<br/>Delay 500 ms"]
    BLOCK["STATE_BLOCKED (2 s)<br/>SOLENOID = LOW<br/>LED: red blink (200 ms)"]

    IDLE -->|"HC-SR04 < 70 cm<br/>enqueue CMD_FACE_TRIG"| COOL
    IDLE -->|"RFID card read<br/>enqueue CMD_RFID_READ + beep 60 ms"| COOL
    COOL -->|"Timeout 5000 ms"| IDLE

    IDLE -->|"CMD_OPEN_GATE (manual=true)<br/>or long press >1.5 s (manual=true)"| AUTH
    COOL -->|"CMD_OPEN_GATE (manual=false)"| AUTH
    BLOCK -->|"CMD_OPEN_GATE (manual=true)"| AUTH

    AUTH -->|"Hall sensor (FALLING / LOW)<br/>if !manual: enqueue CMD_PASS_SUCCESS"| CLOSE
    AUTH -->|"Person left (> start_dist + 50 cm)<br/>if !manual: enqueue CMD_PASS_NOT_COMPLETED"| CLOSE
    AUTH -->|"PASS_TIMEOUT (2000 ms)<br/>if !manual: enqueue CMD_PASS_NOT_COMPLETED"| CLOSE

    CLOSE -->|"After 500 ms"| IDLE
    IDLE -.->|"CMD_BLOCK_GATE or<br/>short press 80..1500 ms"| BLOCK
    COOL -.->|"CMD_BLOCK_GATE or short press"| BLOCK
    AUTH -.->|"CMD_BLOCK_GATE or short press"| BLOCK
    BLOCK -->|"Timeout 2000 ms"| IDLE
```

> **Physical Button Behavior (`OPEN_BTN`, `GPIO20`):**
> * **Long press (`> 1500 ms`):** manual unlock (`is_manual_open = true`, `STATE_AUTHORIZED`, no passage result events sent to the server).
> * **Short press (`80–1500 ms`, on release):** forced lock/block (`SOLENOID = LOW`, `STATE_BLOCKED` for `2 s`).

### ARGB Indication (`24` LEDs)

| State | Effect |
| :--- | :--- |
| `STATE_IDLE` | Smooth blue breathing (`25..255` brightness), any remaining green fades out smoothly |
| `STATE_SCANNING_COOLDOWN` | Dimmed blue background with a bouncing yellow pixel ("scanner") |
| `STATE_AUTHORIZED` | Green bar fills from `0` to `24` over `0–500 ms`, then drains back to `0` over `500–2000 ms` (`PASS_TIMEOUT`) |
| `STATE_CLOSING` | Green bar smoothly fades back into the blue background |
| `STATE_BLOCKED` | Red blink at a `200 ms` half-period |

### Binary RS-485 Protocol (`FrameRS485`, `103` bytes)

Byte order is **Little-Endian** (RISC-V `ESP32-C6`), packed without padding via `#pragma pack(push, 1)`. Baud rate is **`230400 8N1`**, and the device address is **`0x01`** (broadcast frames addressed to `0xFF` are also accepted on RX; replies always use `device_id = 0x01`).

| Field | Type / Size | Description |
| :--- | :---: | :--- |
| `start_byte` | `uint8_t` (1 B) | Start-of-frame marker (`0xAA`) |
| `device_id` | `uint8_t` (1 B) | Device address (`0x01` — this stand, `0xFF` — broadcast accepted on RX) |
| `command` | `uint8_t` (1 B) | Command or event code |
| `data_length` | `uint16_t` (2 B) | Length of valid data in `payload` |
| `event_hash` | `uint8_t[32]` (32 B) | Event identifier/hash |
| `payload` | `uint8_t[64]` (64 B) | Payload data (for `CMD_RFID_READ` — raw card UID bytes, up to `10` B) |
| `crc16` | `uint16_t` (2 B) | `CRC-16/Modbus` checksum (init `0xFFFF`, polynomial `0xA001`) over the first `101` bytes |

### Command and Event Codes

| Code | Constant | Direction | Behavior in Current Firmware |
| :---: | :--- | :--- | :--- |
| `0x00` | `CMD_POLL` | Master → Turnstile | Polls queue: returns the oldest event from `txEventQueue`, or `0xFE` (`CMD_NO_EVENTS`) |
| `0x01` | `CMD_FACE_TRIG` | Turnstile → Master | Queued when `HC-SR04` triggers (`< 70 cm` in `STATE_IDLE`) |
| `0x02` | `CMD_OPEN_GATE` | Master → Turnstile | Immediate echo ack + saves `event_hash` + unlocks solenoid (`STATE_AUTHORIZED`) |
| `0x03` | `CMD_BLOCK_GATE` | Master → Turnstile | Immediate echo ack + saves `event_hash` + blocks gate (`STATE_BLOCKED` for `2 s`) |
| `0x04` | `CMD_PASS_SUCCESS` | Turnstile → Master | Hall sensor triggered during `STATE_AUTHORIZED` (when `!is_manual_open`) |
| `0x05` | `CMD_PASS_NOT_COMPLETED` | Turnstile → Master | `2 s` timeout or person walked away (`> start_distance + 50 cm`) without triggering Hall sensor |
| `0x06` | `CMD_RFID_READ` | Turnstile → Master | `RC-522` card read; raw UID (`4`/`7`/`10` B) is placed in `payload` |
| `0x07` | `CMD_DB_UPDATE` | — | **Reserved** in `enum`; not yet implemented |
| `0xFE` | `CMD_NO_EVENTS` | Turnstile → Master | Reply to `CMD_POLL` when `txEventQueue` is empty |

### Known Quirks of the Current Firmware

- **`CMD_DB_UPDATE (0x07)` is not implemented:** there is no offline flash-based key database (LittleFS/NVS) in this version — verification happens strictly through the server.
- **Unused `STATE_PASSING` state:** declared in `GateState` and handled in `Task_Hardware`/`Task_LED`, but no transition ever enters it (on a Hall trigger in `STATE_AUTHORIZED`, the FSM jumps directly to `STATE_CLOSING`).
- **`is_manual_open` on `CMD_OPEN_GATE`:** if the server sends an unlock command while the FSM is in `STATE_IDLE` or `STATE_BLOCKED`, `is_manual_open` is set to `true` — so `CMD_PASS_SUCCESS`/`CMD_PASS_NOT_COMPLETED` events are not emitted (the passage is treated as a manual operator unlock).
- **`event_hash` behavior during polling:** `Task_RS485` attaches the last saved `current_event_hash` to every `CMD_POLL` reply, including newly queued `CMD_FACE_TRIG` and `CMD_RFID_READ` events.
- **Blocking calls and shared variables:** `STATE_CLOSING` holds for `vTaskDelay(500 ms)` (incoming commands in `uartQueue` wait until it finishes); `Task_RS485` sends to `uartQueue` with `portMAX_DELAY`; `state_timer`, `current_event_hash`, and `is_manual_open` are accessed from multiple tasks without a mutex (less risky for atomic accesses on the single-core RISC-V `ESP32-C6`, but worth keeping in mind for future updates).
- **Solenoid shutoff on abort/timeout:** in `STATE_AUTHORIZED`, `SOLENOID_PIN` drops `LOW` immediately only on a Hall sensor trigger; on timeout or departure, it turns off on the next `Task_Hardware` iteration (`~20 ms`) upon entering `STATE_CLOSING`.
- **`HC-SR04` range:** `pulseIn(..., 11600)` caps distance measurement at roughly `~197 cm` (returns `999.0 cm` when no echo is detected).

---

## How It Works (in Plain English)

Within the **Orbyte System** architecture, the turnstile acts as the **"eyes, ears, and lock"** at the checkpoint. It does not store a user database, run face recognition, or make access decisions — the central server handles all of that. The turnstile's job is to detect a person or card, report it over the wire to the gateway/server, wait for a decision, and operate the lock with clear visual feedback.

1. **Idle mode.** The LED ring smoothly "breathes" blue. Two sensors watch simultaneously: the ultrasonic sensor checks if someone steps closer than `70 cm`, while the RFID reader waits for a card.
2. **Event detection.**
   - *Card tapped:* the turnstile emits a short beep (`60 ms`), remembers the card UID (to ignore repeats for `2.5 s`), and queues a "card presented + UID" event.
   - *Person approached:* the turnstile queues a "start face recognition" event. In both cases, the LED strip switches to a bouncing yellow "scanner" for `5 s`.
3. **Talking to the gateway.** The turnstile **never speaks on the wire unprompted** (multiple devices may share the RS-485 bus). It waits for the server to poll it through the gateway (`CMD_POLL`), and responds with the next queued event — or a short "no events" reply (`0xFE`).
4. **Unlock and passage tracking.** When the server grants access (`CMD_OPEN_GATE`), the turnstile energizes the solenoid lock and runs a `2-second` green countdown bar.
   - *Turnstile rotated:* the Hall sensor detects the passage — the lock closes immediately, and a "passage succeeded" report (`0x04`) is queued.
   - *Walked away or timed out:* if the person moves more than `50 cm` past the starting distance or `2 seconds` elapse, the lock closes and a "passage not completed" report (`0x05`) is queued.
5. **Lockout and manual override.** On denial/block from the server (`CMD_BLOCK_GATE`) or a short button press, the strip blinks red for `2 seconds`. Holding the button (`> 1.5 s`) unlocks the gate manually without reporting to the server.

---

## Repository Structure

```text
orbyte-turnstile/
├── docs/
│   ├── main-board-scheme.png      # Main board schematic (Rev 2.0 DEMO)
│   └── sub-boards-schemes.png     # RFID+sensor and power sub-board schematics
├── src/
│   └── main.cpp                   # Main firmware source (FreeRTOS, FSM, RS-485, RFID, LED)
└── platformio.ini                 # PlatformIO build configuration (verify locally)
```

### Libraries Used

- **[MFRC522](https://github.com/miguelbalboa/rfid)** — `RC-522` RFID reader driver (SPI).
- **[Adafruit NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel)** — addressable LED strip control (`24` LEDs, `NEO_GRB + NEO_KHZ800`).
- **SPI** (built into the ESP32 Arduino core).

---

## Building and Flashing

1. Clone the repository and open it in **VS Code + PlatformIO** (or any preferred environment supporting `ESP32-C6` and the Arduino core).
2. Confirm that `platformio.ini` (or your project config) targets an **`ESP32-C6`** board with the `arduino` framework and the `MFRC522` and `Adafruit NeoPixel` dependencies.
3. Build and upload over the **built-in USB (`USB CDC` / Type-C)** port on the `ESP32-C6 SuperMini`.

> **Note:** `GPIO16` and `GPIO17` (the default `UART0` `TXD0`/`RXD0` pins) are used for `RS-485` (`Serial1`), so no external USB-UART monitor is connected there — flash and monitor through the `ESP32-C6`'s native USB interface. On a successful boot, the buzzer beeps (`150 ms`) and the LED strip sweeps sequentially through red, green, and blue.

---

## Wiring and Power Guidelines

- **`5 V` supply current:** peak load at boot and during operation comes from `24` ARGB LEDs at `brightness = 255`, the `ESP32-C6`, the `HC-SR04`, and the `5 V → 12 V` boost converter driving the solenoid. Use a quality `5 V USB Type-C` supply with ample current headroom (roughly **`≥ 2 A`**, accounting for boost converter efficiency and solenoid inrush).
- **`RC-522` supply voltage:** the `RC-522` operates strictly at **`3.3 V`** — applying `+5V` will destroy it (verify the `U6` circuit before first power-up).
- **RS-485 line:** use **twisted pair** for `A` and `B`, plus a **solid common `GND`** over a short, thick conductor between the turnstile and the `ACU Lite v1` gateway (switching pulses from the `12 V` solenoid can shift a floating ground and trigger `CRC-16` errors at `230400 baud`). On long cable runs, place a `120 Ω` termination resistor at each end of the bus.
- **Lock flyback diode:** do not omit `D6 (1N4007)` on the power sub-board — without it, the inductive kickback when turning the solenoid off will damage MOSFET `Q2`.

---

## Project Components

| Component | Stack | Role | Repository |
| :--- | :--- | :--- | :--- |
| **Orbyte System** | — | Main umbrella repository and overall documentation | [`orbyte-project`](https://github.com/BOD1KK/orbyte-project) |
| **Orbyte Server** | Python, FastAPI, Flask, SQLite, ONNX, OpenCV | Central server, CV service, API, web portal, analytics, and device orchestration | [`orbyte-server`](https://github.com/BOD1KK/orbyte-server) |
| **Orbyte Gateway** | Bare-metal STM32, C/C++, UDP/IP, RS-485 | Transparent `RAW UDP/IP ↔ RAW RS-485` gateway with telemetry | [`orbyte-gateway`](https://github.com/BOD1KK/orbyte-gateway) |
| **Orbyte Turnstile** *(current)*  | RTOS ESP32-C6, C/C++, RS-485 | Turnstile demo stand firmware (with built-in RFID reader) | [`orbyte-turnstile`](https://github.com/BOD1KK/orbyte-turnslite) |
| **Orbyte Client** | Python, PyQt6, REST, WebSocket | Cross-platform security post workstation | [`orbyte-client`](https://github.com/BOD1KK/orbyte-client) |

---


## License

The firmware source code and schematics of **Orbyte Turnstile** are distributed under the **[MIT License](LICENSE)**. You are free to use, study, and modify the project.