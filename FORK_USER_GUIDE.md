# FLAME fork user manual

This guide documents the fork-specific controls and workflow in **massive8ty/fire-cfw-standalone-public**. It supplements the upstream [FLAME user guide](fw/fireseq/USER_GUIDE.md) and focuses on the changes maintained in this fork.

> **Build status:** features described here are implemented in the development branch. A successful automated build verifies the host regression suites and ARM compilation; it does not replace final testing on a physical Akai Fire.

## 1. Track and pattern architecture

The fork uses a 56-track runtime and storage layout:

| Track range | Type | Description |
|---|---|---|
| T1–T32 | Drum / trigger | One track-level MIDI note or CC assignment; each step can have its own velocity, timing and gate data. |
| M33–M56 | Melodic | Per-step note data, including multi-note/chord steps. |

- There are **32 patterns**.
- Each track has its own length from **1 to 128 steps**, allowing independent loop lengths and polyrhythms.
- STEP and MUTE use the same storage-native track order. In the four-row pad view, the bottom row is the first track in the visible group and the top row is the fourth.
- Track colours are shared between STEP and MUTE. The MUTE palette distinguishes neighbouring tracks with contrasting hues.

## 2. STEP mode

STEP is the main sequencer editor. The pads show four tracks and 16 steps at a time.

### Navigation and length

- **GRID left/right:** move between 16-step pages.
- **SELECT:** scroll through tracks.
- **SHIFT + SELECT:** adjust tempo; add ALT for larger tempo increments.
- **Hold STEP + SELECT, turn SELECT:** move through tracks four at a time. Push SELECT during this gesture to jump between the drum and melodic sections.
- **ALT + step:** set the held track's length to the selected step, up to 128.
- Track lengths are independent and are stored per pattern.

### Step editing

- Tap a pad to toggle a step.
- **SHIFT + step:** cycle the step's velocity tier.
- Hold a step and turn **knob 1** for ratchets, **knob 2** for probability, **knob 3** for the melodic note, and **knob 4** for timing.
- Hold a step and press **KNOB MODE** to access the second parameter page. This includes step conditions, locks, melodic chord tones, and drum gate controls where applicable.
- Hold a step and turn **SELECT** to edit its velocity. The display shows the selected step's velocity while it is held.
- **SELECT audition:** push SELECT to toggle step audition; changing a step's note/CC can then be auditioned.
- **Hold a row and turn knob 4:** move the row's events together while preserving their spacing. The edit applies across the full stored step range, not only the visible page.
- **Hold a row, SHIFT + knob 4:** change a drum track between note and CC operation.
- **SHIFT + ALT + track:** clear that track's notes without resetting its configured length.
- **SHIFT + REC:** undo the last pattern-step edit; press again to redo. Undo covers pattern step/length edits, not global assignments such as channel, note, mute or tempo.

### Drum gate length

T tracks retain a gate/held duration for recorded and edited drum steps. The STEP view displays gate spans as dim continuation cells after the trigger step. Gate length is distinct from ratchets and from the track's overall length. A drum track that sends CC does not use note gate duration.

### Drum note map

Use **BROWSER > Note Map** to set a root note and apply a chromatic or major mapping to drum-track note assignments. This updates track assignments, not the individual pattern's step contents.

## 3. MIDI recording and track assignment

### Manual arming

- Hold **REC** and press a track row/button in a track view to arm that track.
- Repeat the gesture to disarm it.
- The display identifies the armed track and shows its MIDI channel and note assignment (or per-step note status for melodic tracks).
- Arming is a live session state, not a saved pattern setting.

### MIDI Auto In

The configurable MIDI Auto In channel is used to route incoming MIDI to the armed track. Incoming notes are recorded against the armed track and use that track's assigned output channel. The routing and recording logic covers the full T1–T32 and M33–M56 range.

### Count-in and transport

- **REC + PLAY:** start a three-beat count-in before recording.
- PLAY starts/stops transport; STOP stops and rewinds.
- **SHIFT + PLAY:** toggle MIDI clock output.
- External MIDI clock can drive playback when received.
- The selected pattern start bar is respected when playback starts.

## 4. MUTE mode: tracks, patterns and snapshots

MUTE mode is the combined track mute and pattern launcher.

### Pad layout

- The left half represents the 56 tracks, in the same four-row track order as STEP.
- The right half represents the 32 pattern slots.
- Pattern slots are displayed eight at a time. Use **ALT + GRID left/right** to select banks:
  - **Bank A:** patterns 1–8
  - **Bank B:** patterns 9–16
  - **Bank C:** patterns 17–24
  - **Bank D:** patterns 25–32
- While ALT is held, the OLED shows the active bank name in the top-right header in place of the BPM readout.
- Without ALT, **GRID left/right** selects the playback starting bar for the current pattern. The OLED shows the selected bar.
- Holding a track row and using GRID changes that track's length in 16-step increments.

### Mute quantisation

The fourth side button cycles the mute timing mode in this order:

1. **once** — apply the change immediately.
2. **beat** — apply on the next quarter-note beat.
3. **bar** — apply on the next bar boundary.
4. **pattern** — apply at the active pattern boundary.

Queued changes are shown on the pads until they take effect. A newly queued unmute/launch target blinks white. A currently playing track that is queued to mute keeps its own track colour until the change is applied. Unmuted populated tracks pulse in time with the quarter-note beat during playback; muted populated tracks remain dim. Empty tracks stay dark unless an armed/active indication applies.

### Snapshot recall and save

The first two side buttons are the snapshot controls:

- **Button 1 — snapshot recall:** recall the saved snapshot for the current pattern.
- **Button 2 — snapshot save:** save a snapshot for the current pattern.

Snapshots are pattern-local. They store that pattern's mute state and the configured fader values/positions. While playback is running, recalled mute changes follow the currently selected MUTE quantisation; while stopped, mute states are applied immediately. Fader values are restored as part of recall.

The OLED guidance labels these controls **1 snapshot recall** and **2 snapshot save**.

### STACK

- Hold **ALT** and tap a track to toggle that track's STACK membership.
- STACK membership is binary and global per track.
- STACK tracks layer with their peers instead of being mutually exclusive within the same four-track column.
- The ALT help screen identifies STACK mode, the toggle gesture and the lit membership state.

### Pattern and track copy

MUTE mode supports hold-and-destination copy gestures:

- Hold a source track and tap a destination track to copy its step data.
- The track-copy gesture can target another pattern as well as another track.
- Hold a source pattern and tap a destination pattern to copy the pattern.
- Copy operations use the sparse step-copy helper; cross-type track copies translate drum and melodic note data appropriately.
- The copy source/destination is latched for the gesture and consumed before the copy, preventing a held gesture from being replayed accidentally.
- Pattern colour can be edited from the pattern launcher using the pattern hold/recolour workflow.

### Pattern chains

Hold **PATTERN/SONG** and tap pattern pads to build a chain. The MUTE display shows the current chain. A normal pattern tap selects/queues a pattern; ALT provides the immediate-launch behaviour. PATTERN/SONG also opens the song editor when tapped without adding a chain gesture.

## 5. Pattern knob banks

The Pattern context has its own configurable knob banks. Each knob assignment stores its MIDI CC, channel and value behaviour. The bank selection and assignments are retained in the device's saved settings. In MUTE mode, knob activity can be directed to the armed track (or the held track preview) and the display reports live CC values.

## 6. Storage, firmware scope and USB

- Pattern step data is stored sparsely; only populated steps consume the shared step pool.
- Pattern-local mute snapshots are appended to the global settings record without moving the legacy fields that existing saves depend on.
- The fork removes the unused Paint module and the separate MCU/HUI DAW-surface and ORC host-mode modules from this firmware build.
- The sequencer USB MIDI implementation is retained. The build pins the known-good TinyUSB revision **9beae8daa59b67bcf401eea3310c21827cf2105d**. Do not casually update this dependency: restoring the compatible TinyUSB revision previously resolved a USB MIDI enumeration problem.
- The CI workflow runs host regression suites, compiles the ARM firmware, verifies the 98,304-byte image and EndOfFlashToken, and uploads the firmware artifacts.

## 7. Validation and hardware checklist

Before relying on a new build in a live setup, test the actual Fire:

1. Confirm the device enumerates as **FLAME** and the MIDI input/output ports are available.
2. Play drum and melodic tracks across the full track range; check MIDI notes, channels, CCs and note-offs.
3. Check independent track lengths and GRID page navigation.
4. Record with manual arming, MIDI Auto In and REC + PLAY count-in.
5. In MUTE, test each quantisation mode, same-column track switching, quarter-note LED pulse and pattern-bank navigation.
6. Save and recall snapshots on more than one pattern; verify mute states and fader values remain pattern-local.
7. Toggle STACK membership and confirm stacked tracks layer as expected.
8. Test cross-track and cross-pattern copies, including drum-to-melodic and melodic-to-drum copies.
9. Power-cycle and confirm saved patterns, settings and USB MIDI enumeration remain intact.

Automated CI success is a software/build gate. It is not a claim that every item above has been physically tested on hardware.
