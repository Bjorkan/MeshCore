# PowerSaving + MishMesh integration

## Source revisions

- Official three-way reference: MeshCore companion v1.18.0, `81dbae592ffad40b4212bc0b37e82b38da08f4bc`
- PowerSaving v18: `ec78b0b341b5ccc049a1abf62073bae2c16ba3a8`
- MishMesh v1.7.0: [burakcan/MeshCore-mishmesh](https://github.com/burakcan/MeshCore-mishmesh), `1809e67429e2facb68155fb6c23ee9f127e7b6c6`

The integration is now developed on `main`. The pre-integration main history is retained
in `backup/main-before-mishmesh`. The import script documents the original three-way
merge; it is not intended to be rerun over an already integrated checkout.

## Device settings

Settings > Power saving has CPU/GPS sleep, guarded RXPS profiles (Off,
Conservative, Balanced, Max), live effective RX state and failure count, and
GPS sleep interval (5–120 minutes). RXPS can be independently enabled or
disabled. The advanced upstream CLI still supports other settings. The local
menu deliberately does not offer unguarded RX profiles. Actual RX state
may be continuous during calibration, TX or fallback; hardware timing is
reapplied when the local radio preset changes.

GPS interval is persisted separately from the telemetry reporting interval.
GPS may wake for a requested fix; each normal cycle is limited to 10 minutes.
Manual time mode suppresses RTC writes without blocking completion of a
successful GPS cycle. Disabling CPU/GPS saving wakes a sleeping GPS if GPS
is enabled. GPS-off is still controlled independently in MishMesh.

## Builds and tests

The integration workflow builds six UF2 variants: Wio Tracker L1 OLED,
Wio Tracker L1 E-Ink, and GAT562 30S Mesh Kit, BLE and USB for each.
Build outputs include SHA256 checksums. No proprietary emoji glyph overlay
is distributed. PlatformIO commands can also be run locally, e.g.:

    pio run -e WioTrackerL1_companion_radio_ble_mishmesh
    pio test -e native -f test_rx_power_saving -f test_mishmesh_prefs -f test_mishmesh_settings

## Hardware validation (required before production use)

- Back up existing node identity, contacts, channel keys and messages.
- Verify upgrade and fresh install separately.
- Measure current at identical SF/BW, display state and GPS mode, with RXPS
  off and with guarded presets. Test packet delivery and ACKs.
- Verify local radio profile changes, GPS wake/sleep/manual time, BLE/USB,
  buzzer, buttons, alarms, notifications, and E-Ink sleep-face retention.
- Check low-memory behavior and persistence after reboot.
- Do not infer validated battery life or RF performance from successful CI alone.

The `ENABLE_MISHMESH` build flag is set only for the six MishMesh targets.
Standard companion targets keep PowerSaving and common serial helpers without
linking the on-device message store, discovery buffers or MishMesh UI hooks.

## Reduced flash footprint

The on-device Repeater > Manage hub (remote status, CLI, settings, actions,
ACL, identity and neighbor/region administration) has been removed from all
six MishMesh builds, including its adapter buffers. Repeater discovery, ping,
contact telemetry, local off-grid repeater mode and room-server chat/login
remain. Standard MeshCore remote management via a connected phone or desktop
client and the separate repeater/room-server firmware are unchanged.

## Reduced feature set

Removed the 2048 game and Arduboy runtime, world-clock and Pomodoro applet logic,
and six Cyrillic keyboard layouts and their bitmap ranges. Stopwatch, timer,
alarm, local timezone and existing DST rules remain. The timezone picker now
lists 34 distinct UTC offset/rule pairs instead of 58 named cities; the numeric
legacy mapping preserves previous timezone selections. Old world-clock and
Pomodoro storage records are ignored. Removed keyboard selections fall back
to English; Swedish and other Latin layouts remain. Unsupported Cyrillic is
rendered with placeholder glyphs locally, but UTF-8 message transport and
storage remain unchanged.
