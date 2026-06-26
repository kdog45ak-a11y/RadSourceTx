# RadSourceTx

RadSourceTx is a BLE telemetry transmitter for the SadEye radiation simulator hardware. It runs on a nice!nano v2 / nRF52840 source board and continuously advertises simulated source metadata as BLE manufacturer-specific data.

The SadEye detector hardware scans for these advertisements, reads the source telemetry, and uses received signal strength (RSSI) as a proximity signal. As the transmitter moves closer to the detector, the receiver interprets the stronger RSSI as a higher simulated dose rate. The transmitted activity code scales the simulated source strength, while the isotope ID provides source metadata for compatible receiver firmware.

This is simulator/training firmware. It is not a radiation instrument and does not measure ionizing radiation.

## Credit

Jeral Innovations developed the SadEye telemetry format and system design.

## Intended Hardware

- Source transmitter: nice!nano v2 or compatible nRF52840 board
- Receiver/display: SadEye hardware running compatible receiver firmware, such as a SadEye simulator sketch that parses the `rad_source_tlm_t` manufacturer-data packet
- USB cable for programming and optional serial control

No external wiring is required for the transmitter-only board. Power the board by USB or battery after programming.

## Telemetry Format

RadSourceTx advertises BLE manufacturer-specific data every 20 ms. The packet uses company ID `0xFFFF`, followed by a 13-byte little-endian payload:

| Offset | Field | Type | Description |
| ---: | --- | --- | --- |
| 0 | Protocol version | `uint8_t` | `0x01` |
| 1 | Message type | `uint8_t` | `0x01` telemetry |
| 2 | Source ID | `uint32_t` | Derived from the nRF device ID |
| 6 | Sequence | `uint16_t` | Incremented periodically |
| 8 | Isotope ID | `uint8_t` | `1` Cs-137, `2` Co-60, `3` Am-241 |
| 9 | Activity code | `uint16_t` | Relative simulated source strength |
| 11 | Battery voltage | `uint16_t` | Millivolts |

Default settings:

- Isotope ID: `1` (Cs-137)
- Activity code: `3000`
- BLE name: `RAD_SOURCE`
- BLE transmit power: `+8 dBm`
- Advertising interval: `20 ms`

## Programming

These commands assume Arduino IDE 1.8.x is installed at the default Windows path and the nice!nano nRF52 board package is installed.

From this directory:

```powershell
cd C:\Users\kdog4\OneDrive\Documents\Arduino\RadSourceTx
```

Verify the sketch:

```powershell
& 'C:\Program Files (x86)\Arduino\arduino_debug.exe' --verify --board nicenano:nrf52:nicenanov2pf '.\RadSourceTx.ino'
```

Upload the sketch, replacing `COMx` with the port shown for the board:

```powershell
& 'C:\Program Files (x86)\Arduino\arduino_debug.exe' --upload --port COMx --board nicenano:nrf52:nicenanov2pf '.\RadSourceTx.ino'
```

The board may re-enumerate during upload. If the first upload attempt cannot find the port, put the board into its bootloader/DFU mode and retry with the newly assigned COM port.

## Serial Commands

Open a serial monitor at `115200` baud.

| Command | Effect |
| --- | --- |
| `s` | Print current source status |
| `a <value>` | Set activity code, for example `a 3000` |
| `i 1` | Set isotope to Cs-137 |
| `i 2` | Set isotope to Co-60 |
| `i 3` | Set isotope to Am-241 |

Changing activity or isotope updates the advertised telemetry on the next advertising refresh.

## Use With SadEye Hardware

1. Program the SadEye detector hardware with compatible receiver firmware.
2. Program a nice!nano v2 source board with `RadSourceTx.ino`.
3. Power both boards.
4. Move the source board closer to or farther from the detector.
5. Adjust the source activity over serial if you need a stronger or weaker simulated source.

The detector should return to background behavior when the telemetry becomes stale or the source is out of range.
