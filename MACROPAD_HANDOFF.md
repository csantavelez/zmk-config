# Claude macro pad — build handoff

Context for the ZMK config work. Hardware is built and soldered; firmware is next.

## Hardware
- Controller: nRF52840 pro micro (nice!nano-compatible clone). Board silkscreen uses nRF pin numbers (e.g. `011` = P0.11, `104` = P1.04).
- Display: nice!view (Sharp memory LCD, 3-wire SPI), labels SCS / GND / 3V-5V / SCLK / SI.
- Encoder: EC11 with push switch.
- Keys: 3 × Kailh Choc v1, hand-wired, direct pin per key (no matrix, no diodes). Each key / encoder push goes pin → GND, so use active-low + pull-up.
- Power: USB only, no battery, no power switch.
- Case: 3D printed (3-key version, 64.8 × 47.8 × 15.5 mm).

## Physical layout
```
[ nice!view ]  (ENC)
[ K1 ][ K2 ][ K3 ]
```

## Pin map (as soldered)
| Function | Board label | nRF pin | pro_micro index |
|---|---|---|---|
| nice!view SCS (CS) | 008 | P0.08 | 0 (D0) — NOT the default D1, override needed |
| nice!view SCLK (SCK) | 017 | P0.17 | 2 (D2) — swapped vs. the usual wiring |
| nice!view SI (MOSI) | 020 | P0.20 | 3 (D3) — swapped vs. the usual wiring |
| nice!view 3V-5V | VCC (3.3 V) | — | — |
| nice!view GND | GND | — | — |
| Encoder A | 022 | P0.22 | 4 |
| Encoder B | 024 | P0.24 | 5 |
| Encoder push | 100 | P1.00 | 6 |
| K1 | 011 | P0.11 | 7 |
| K2 | 104 | P1.04 | 8 |
| K3 | 106 | P1.06 | 9 |
| Encoder C + all key/push grounds | GND | — | — |

The nice!view is mounted upside down relative to its native scan order, so the firmware flips the screen 180°.

## Firmware notes
- ZMK, board `nice_nano_v2` (or nice_nano), shield: custom (e.g. `claude_pad`) + `nice_view`.
- kscan: `zmk,kscan-gpio-direct`, 4 inputs (K1, K2, K3, encoder push), `(GPIO_ACTIVE_LOW | GPIO_PULL_UP)`.
- Encoder: `alps,ec11` on P0.22/P0.24 with pull-ups, `steps = <80>`, `triggers-per-rotation = <20>`; enable `CONFIG_EC11=y`, `CONFIG_EC11_TRIGGER_GLOBAL_THREAD=y`; sensor-bindings in keymap.
- nice!view CS override (soldered to 008 instead of default 006):
  ```dts
  &nice_view_spi {
      cs-gpios = <&pro_micro 0 GPIO_ACTIVE_HIGH>;  /* 008 = P0.08 = D0 */
  };
  &uart0 { status = "disabled"; };  /* free P0.06/P0.08 from debug UART */
  ```
- Nothing else uses P0.08.

## Keymap
- K1: previous track
- K2: play/pause
- K3: next track (hold: layer 1)
- Encoder turn: volume
- Encoder press: mute
- Hold K3 + encoder press: `&bootloader`, for reflashing

## Done so far
- Case STLs printed/printable; switches, encoder, nice!view, controller soldered per pin map above.

## Next
1. Create shield files (`.overlay`, `.keymap`, `.conf`, `Kconfig.shield`, `Kconfig.defconfig`, `.zmk.yml`) in the zmk-config repo.
2. Add to `build.yaml`: `board: nice_nano_v2`, `shield: claude_pad nice_view`.
3. Build via GitHub Actions, flash UF2 (double-tap RST), test each key, encoder, screen.

## Host setup
The screen shows the current track, sent by `tools/now_playing.js`. It asks
macOS what is playing every 2 seconds and writes `<title>|<artist>` to the
pad's USB serial port, which it finds by the USB name "Claude Pad". Start it
now and at every login:

```
cp tools/local.macropad.now-playing.plist ~/Library/LaunchAgents/
launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/local.macropad.now-playing.plist
```

To stop it, run `launchctl bootout gui/$(id -u)/local.macropad.now-playing`
and delete the copied plist.

It reads the track through MediaRemote, a private macOS framework (works on
26.7), so a macOS update can break it. The pad's font is ASCII only: accents
are dropped and other scripts are romanized.

If the screen looks wrong:

- "no host": nothing has reached the pad since it was plugged in.
- "Nothing playing" during playback: run `tools/now_playing.js --print` to see
  what macOS reports.

To test the firmware without the helper, write to the pad directly:

```
printf 'Title|Artist\n' > /dev/cu.usbmodem312301
```

Use `cu`, not `tty`: `tty` blocks waiting for carrier detect.
