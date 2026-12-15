# MagTag Wi-Fi diagnostic

A hotspot and ESP-NOW check with no LaneTime code, for telling firmware faults from radio or power faults.

| Env | What it runs |
|---|---|
| `magtag` | Explicit AP+station mode, hotspot, ESP-NOW broadcast each second |
| `apsta` | Explicit AP+station mode and hotspot, no ESP-NOW |
| `plain` | Hotspot only, as the Arduino core sets it up |

Hotspot `LaneTime-DIAG`, key `jnstest2`, channel 6. The page at `http://192.168.4.1` shows phones joined and ESP-NOW counts. Pixel 1 is green while the hotspot is up, pixel 2 blue while a phone is joined, and pixel 3 flashes white for each ESP-NOW packet heard. Serial (115200) logs joins, leaves, addresses given out, and a status line every 10 s while a monitor is open.

Power the MagTag from its battery or a wall charger while testing. Computer USB power was enough to stop phones joining on 2026-12-15.
