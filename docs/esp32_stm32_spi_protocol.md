# URC Inter-MCU SPI Protocol (ESP32-S3 ↔ STM32G431)

Version 1.0

## 1. Physical Layer

| Parameter | Value |
|---|---|
| Controller | ESP32-S3 |
| Peripheral | STM32G431 (SPI1, full-duplex peripheral, hardware NSS) |
| Mode | 0 (CPOL=0, CPHA=0) |
| Clock | 10 MHz (design tolerates up to 20 MHz; single define per side) |
| Frame size | 20 bytes, fixed, both directions |
| Cycle rate | ~100 Hz, controller-initiated, continuous |
| Byte order | Little-endian for all multi-byte fields |

Wiring:

| Signal | ESP32-S3 GPIO | STM32G431 pin | Net |
|---|---|---|---|
| SCK | 18 | PA5 | SCK1/18 |
| PICO (ESP32 out → STM32 in) | 17 | PA7 | PICO1/17 |
| POCI (STM32 out → ESP32 in) | 21 | PA6 | POCI1/21 |
| CS (NSS) | 16 | PA4 | STM32_CS/16 |

## 2. Cyclic Frame

One SPI transaction exchanges a full command frame and a full telemetry
frame simultaneously (full duplex). CS low for exactly 20 bytes.

### 2.1 Command frame (ESP32 → STM32, PICO)

| Offset | Field | Type | Description |
|---|---|---|---|
| 0 | sync | u8 | `0xA5` |
| 1 | cmd | u8 | `0x00` = cyclic only; nonzero = config request (§4) |
| 2 | seq | u8 | Rolling counter, incremented per frame |
| 3 | duty1 | i16 | Motor 1 duty, −32768…+32767 = 100% reverse…forward; 0 = brake |
| 5 | duty2 | i16 | Motor 2 duty |
| 7 | duty3 | i16 | Motor 3 duty |
| 9 | duty4 | i16 | Motor 4 duty |
| 11–18 | config payload / reserved | 8 bytes | All-zero unless `cmd` ≠ 0 |
| 19 | crc | u8 | CRC-8/SMBus (poly 0x07, init 0x00) over bytes 0–18 |

### 2.2 Telemetry frame (STM32 → ESP32, POCI)

| Offset | Field | Type | Description |
|---|---|---|---|
| 0 | sync | u8 | `0x5A` |
| 1 | status | u8 | Bit flags (§3) |
| 2 | seq_echo | u8 | `seq` of the last command frame the peripheral accepted |
| 3 | enc1 | i32 | Motor 1 cumulative encoder count |
| 7 | enc2 | i32 | Motor 2 cumulative encoder count |
| 11 | enc3 | i32 | Motor 3 cumulative encoder count |
| 15 | enc4 | i32 | Motor 4 cumulative encoder count |
| 19 | crc | u8 | CRC-8/SMBus (poly 0x07, init 0x00) over bytes 0–18 |

Duty values map linearly onto PWM duty cycle; the STM32 applies sign as
direction (DRV8256P IN1/IN2 phase) and magnitude as duty. Zero = **brake**
(IN1 = IN2 = 1, both low-side FETs on, motor terminals shorted). The
protocol has no coast command; coasting is only entered via driver sleep
(SET_ENABLE, §4) or the watchdog stopped state (§5).

## 3. Status Byte

| Bit | Name | Meaning |
|---|---|---|
| 0 | watchdog_stopped | Outputs zeroed due to comms timeout; auto-clears on next valid frame |
| 1 | cmd_crc_error | Last received command frame failed CRC/sync check; clears on next valid frame |
| 2 | config_ack | Set when bytes 3+ carry a config response (§4) |
| 3–7 | reserved | 0 |

## 4. Config Request/Response

Config requests ride in the cyclic frame header (no separate transaction
type exists — the peripheral can only speak when clocked). The controller sets
`cmd` ≠ 0 with a payload in bytes 11–18; the peripheral executes it and returns
the response in the **next** frame, setting `status.config_ack` and placing
the response in telemetry bytes 3–10 (overlapping encoder slots for that
one frame). The response is tagged with the same `cmd`.

When `config_ack` is set, telemetry layout is:

| Offset | Field | Description |
|---|---|---|
| 1 | status | `config_ack` = 1 |
| 2 | seq_echo | seq of the requesting command frame |
| 3 | cmd_echo | `cmd` this is the response to |
| 4 | result | 0 = OK, nonzero = error code |
| 5–10 | payload | Per-cmd response data |
| 11–18 | reserved | 0 |
| 19 | crc | CRC-8 as usual |

Defined commands:

| cmd | Name | Request payload | Response payload |
|---|---|---|---|
| 0x01 | GET_VERSION | — | major u8, minor u8, patch u8 |
| 0x02 | SET_ENABLE | enable u8: 0 = sleep, 1 = awake | — |
| 0x03 | RESET_ENCODERS | motor bitmask u8 | — |

SET_ENABLE drives the nSLEEP pin shared by all four DRV8256P drivers
(STM32 PF1); it is global, not per-motor. 0 pulls nSLEEP low: all
H-bridges go Hi-Z (motors coast), drivers enter ~2 µA sleep. 1 raises
nSLEEP: drivers wake (~1 ms wake-up before outputs respond). The drivers
boot awake (firmware raises nSLEEP at init).

The comms watchdog is always enabled and fixed at 500 ms; it is not
configurable.

## 5. Failure Semantics

### 5.1 Peripheral side (STM32)

- A frame with bad sync or CRC is discarded entirely; duties are not
  updated and `cmd_crc_error` is set for the next telemetry frame.
- Watchdog: if no valid frame arrives within **500 ms**, all four motor
  outputs are driven to coast (IN1 = IN2 = 0) and `watchdog_stopped` is
  set. The watchdog does not touch nSLEEP — but note the interaction: if
  the drivers were asleep and the IN pins become active, the drivers
  wake. The watchdog therefore uses coast (inputs inactive), never
  brake, so a sleeping board stays asleep through a link timeout.
- Recovery is **automatic**: the first valid frame clears
  `watchdog_stopped` and duties from that frame take effect immediately.

### 5.2 Controller side (ESP32)

- A telemetry frame with bad sync or CRC is discarded; last-good encoder
  data is retained.
- **500 ms** of consecutive bad/missing telemetry is treated as link-dead:
  the controller stops sending nonzero duties (sends zero-duty frames) and
  reports the link fault upward.

## 6. Known Limitations / Future Revisions

- No READY/IRQ handshake lines on the current PCB; the peripheral cannot signal
  the controller asynchronously and the controller cannot know when the peripheral has
  loaded its response. A future PCB revision may add handshake lines and
  revise this protocol accordingly.
- DRV8256P nFAULT pins are not routed to the STM32, so driver hardware
  faults (overcurrent, thermal) are invisible to this protocol.
- The SPI link uses GPIO-matrix pins on the ESP32-S3 (IO-MUX SPI pads are
  used by the CAN FD controller), capping the bus at ~40 MHz. Non-issue at
  the current 10 MHz operating point.
