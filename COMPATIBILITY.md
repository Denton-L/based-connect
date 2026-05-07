# Device Compatibility

Per-device feature status. If you test a feature on a device not listed here,
or test a feature marked `?`, please open a PR updating this table.

## Status codes

| Code | Meaning |
|------|---------|
| `Y` | Confirmed working |
| `N` | Confirmed not available on this device |
| `P` | Partial — works with caveats (see Notes column) |
| `?` | Untested or unknown |

## Feature matrix

| Feature | QC35 | SoundLink II | NC 700 | Notes |
|---------|:----:|:------------:|:------:|-------|
| Basic connection / init | Y | Y | Y | |
| `--firmware-version` | Y | Y | Y | NC 700 returns an 18-byte version string; `VER_STR_LEN` expanded to 32 |
| `--serial-number` | Y | Y | Y | |
| `--battery-level` | Y | Y | Y | NC 700 returns a 3-byte payload; only the first byte (level) is used |
| `--device-id` | Y | Y | Y | |
| `--device-status` | Y | Y | P | NC 700: name/language/auto-off read correctly; NC level step fails (see protocol notes) |
| `--name` | Y | Y | ? | get_name mask was fixed to accept NC 700's encoding byte; set not yet tested |
| `--prompt-language` | Y | Y | Y | NC 700: setting applied, no confirmation response |
| `--voice-prompts` | Y | Y | Y | NC 700: setting applied, no confirmation response |
| `--auto-off` | Y | Y | Y | NC 700 sends a full confirmation response |
| `--noise-cancelling` | Y | N | P | NC 700: set applied (no confirmation response); read-back uses a different subcategory and payload format (see protocol notes) |
| `--pairing` | Y | Y | Y | NC 700: setting applied, no confirmation response |
| `--paired-devices` | Y | Y | P | NC 700: device addresses read correctly; connection status parsing fails (enum values differ) |
| `--connect-device` | Y | Y | ? | |
| `--disconnect-device` | Y | Y | ? | |
| `--remove-device` | Y | Y | ? | |
| Sidetone / self-voice level | ? | N | ? | Not yet implemented; needs packet capture from Bose Music app |
| Conversation mode | ? | N | ? | Not yet implemented |
| Volume control | ? | Y | ? | Not yet implemented; see details.txt |

## Device IDs

Device IDs are returned by `--device-id` and are used internally to gate
features like noise cancelling. Add new entries here as they are discovered.

| Device | Device ID | Noise cancelling |
|--------|-----------|:----------------:|
| QuietComfort 35 (gen 1) | `0x400c` | Y |
| QuietComfort 35 II | `0x4020` | Y |
| SoundLink II | `0x4014` | N |
| NC 700 | `0x4024` | Y |

## Tested firmware versions

| Device | Firmware |
|--------|----------|
| QuietComfort 35 | 1.06, 1.2.9, 1.3.2 |
| SoundLink II | 2.1.1 |
| NC 700 | 1.1.4-1144+be3bf4b |

## Protocol notes by device

### QuietComfort 35 / SoundLink II
Original target devices. All set commands receive a confirmation response that
is read back and verified.

### NC 700 (firmware 1.1.4-1144+be3bf4b)

**Set commands**: The device applies settings but sends no confirmation packet
for most commands (`--voice-prompts`, `--prompt-language`, `--noise-cancelling`,
`--pairing`). `--auto-off` is the exception — it does return a full confirmation.
The program detects missing confirmations via `EAGAIN` on the response read and
treats it as success.

**Response lengths**: Several responses use longer payloads than on QC35.
`--firmware-version` returns 18 bytes (QC35: 5). `--battery-level` returns
3 payload bytes (QC35: 1); the first byte is the level percentage.

**Name encoding**: The name response includes an encoding byte (0x01 on NC 700,
0x00 on QC35) that the original mask incorrectly rejected. Both values are now
accepted.

**Noise cancelling read-back**: The NC 700 uses subcategory `0x05` for the noise
cancelling status packet (QC35 uses `0x06`), and the payload is 3 bytes in a
different order (`0x0b [LEVEL] [?]` vs QC35's `[LEVEL] 0x0b`). This causes
`--device-status` to fail at the NC level step. A Bluetooth HCI capture of the
Bose Music app changing NC levels on an NC 700 is needed to confirm the exact
payload layout before this can be fixed.

**Paired devices**: The device addresses are read correctly but the connection
status byte uses values outside the `DC_ONE`/`DC_TWO` enum range expected by the
original code. The NC 700 supports multipoint (two simultaneous connections) so
additional status values are likely. A capture is needed to map them.
