# LaneTime | First club trial

**One supervised lane, 10 m from start to finish.** This build checks whether both reflective beams detect a BMX wheel reliably. It makes no precision or competition timing claim. The 10 m is along the track. The optical path to each reflector is across the lane.

## Load the three live targets together

Use the same branch, system ID and channel on all three. With one USB target connected at a time, run these from the repository root. Select magtag_legacy instead of magtag only for the older panel. Keep the previous images for rollback.

~~~sh
pio run -d firmware/controller -e magtag -t upload
pio run -d firmware/finish-sensor -e c6_fn1 -t upload
pio run -d firmware/lane-display -e c6_lane1 -t upload
~~~

Do not use the bench or sync-only images. Keep your existing regulated power arrangement and verify the receiver has 3.3 V logic. Retain the current board pin maps (MagTag D10 and GPIO18, Beetle C6 GPIO6 and GPIO7, TX then RX). The M5Stamp pin numbers do not carry over. Check the actual Seeed module cable pin order. Never feed the receiver from a 5 V socket.

## Power ST-1 properly

Run the MagTag from its battery or a USB wall charger. A computer's USB port, or a poor cable, can starve its Wi-Fi radio: the hotspot still shows up, but phones fail with "Unable to join the network". Use the computer only for flashing.

## Set up and check the optics

1. Join the MagTag hotspot using its QR code. If the page closes, stay connected and visit http://192.168.4.1 in a browser. No club router or SPLIT credentials are needed. Keep access to the network key with the coach.
2. In **Setup**, choose **Anonymous Free-ride**, leave the hold at 10 s, then **Apply setup**. Check the Run page says Free-ride, one lane, 10 m. Repeat after a reboot. Flying outside Free-ride uses the original RAM effort queue. Do not select that mode for a no-recording trial.
3. On **IR**, select ST-1, then repeat for FN-1. Start at PWM 8/256, 38 kHz, 200 µs break confirmation and 20 ms clear. These are trial values. Apply tests the new settings. Apply and save stores PWM and confirmation locally on that post. TX always restarts on. Wait for the FN-1 acknowledgement and check the applied values. A failed save may leave the adjustment active until reboot.
4. With both posts idle, remove each reflector independently and check loss of return. Replace it, wait for clear and pass a real wheel through at different positions. A clear signal alone cannot identify the reflector or show optical margin. Check at actual lane width, with the lids fitted and in the intended light. Adjust PWM independently. If blocking a beam produces no raw breaks, investigate the optical path before changing confirmation.
5. Clear counters under **Stats** with FN-1 online. Check the acknowledgement. A change to optical settings resets that post's beam statistics. Raw breaks count signal losses, including spokes and rear wheels. The confirmed count includes any qualified interruption even outside a timed run. Compare **Starts** and **Finishes** against an independent tally of actual passes.

## Dry run before admitting riders

- Tap **Start / resume**. Wait for **Armed**. Leave the lane empty for at least 60 s. Interrupt ST-1 and then FN-1. Check one time on the phone and LN-1, followed by the speed scroll. At 10 m, 1.500 s corresponds to 24.0 km/h.
- Wait for automatic rearm, then repeat with the phone asleep. The countdown begins at reveal. Check the course and run-out yourself before each rider. The software only knows about its sensors.
- Try **Pause** and the MagTag CANCEL button. Both abort a live attempt and stop automatic rearming. Resume deliberately. End session stops cycling but keeps anonymous settings selected.
- Interrupt only ST-1. After 30 s expect a fault and no automatic retry. Cancel to reset, wait for fresh status and resume. Also test loss of FN-1 communication. Stop if any fault is unexplained.
- A missing start may leave the unit armed. An observer must flag it and cancel before the next rider. If the finish trigger was missed, keep the next rider out until reset. Do not rely on the next interruption to close the previous effort.

## Trackside tally

Use no names, tags or rider records. For each block, count physical passes independently. Total the starts, finishes, missed starts, missed finishes, duplicates, phantom readings and faults. Note light, lane width, PWM and threshold on each post. Check the last result before the next arm. Tallies on the devices are volatile. A power cycle clears them. A fault count includes timeouts.

| Block | Physical passes | Starts | Finishes | Missed / extra | Conditions |
| --- | --- | --- | --- | --- | --- |
| Wheel walk-through | | | | | |
| Rolling approaches | | | | | |
| Sprint approaches | | | | | |
| Changed light | | | | | |

Aim for 50–100 supervised passes without a missed or extra result. If the first block fails, isolate one variable and repeat it before adding riders.

## Implementation notes

- The ST-1 phone app uses session-scoped one-lane Flying timing with anonymous auto-rearm. It does not enrol riders or append these runs to the upload queue. It does not delete previously queued coached efforts. Configuration, network credentials and deliberately saved optics are independent of rider information.
- Wire version 5 stays in use. ARM value 0x46524545 selects an anonymous wait on FN-1. The one-lane Flying controller Status combination Armed + Cued while waiting renews LN-1's pending timer. All clocks, freshness checks and the usual reveal remain local to LaneTime. An old LN-1 image can lose a result after 32 s waiting.
- LN-1 listens passively. Its connectivity cannot be confirmed on the phone. Check it visually. A completed attempt on ST-1 does not prove LN-1 displayed it.
- IR01 frames are separate, 41 bytes, broadcast on the existing network. FN-1 checks the bound controller address, session, destination boot and increasing sequence before applying an idle command. FN-1 reports every half second when the radio is free. Radio frames are not cryptographically authenticated. Use on a controlled test installation only.
- Clear time stays fixed. Threshold range is 100–5000 µs. FN-1 reports 24-bit beam counts and widths up to 65,535 µs. The run counters are independent. Typical rider speed, sunlight, reflectivity and receiver latency all require field validation.
- Verify native tests with each firmware subdirectory's tests/run.sh and run node firmware/controller/tests/phone_ui.js from the root. The simulated long-wait regression exercises the controller, finish and display together.
