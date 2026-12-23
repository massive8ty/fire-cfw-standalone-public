# Akai Fire FLAME: A Custom Firmware Project

-*even better than what I wanted this thing to be in the first place* -

## Fork user manual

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

---

## Changes introduced in this fork

This section records the additions and changes made in this fork on top of the upstream FLAME
firmware. It covers committed firmware changes on the development branch; features described
below are source/build features and are not all independently hardware-verified.

### STEP editing and track workflow

- **Step and track microtiming:** hold a step and turn knob 4 to adjust that step's timing;
  hold a track row button and turn knob 4 to move the track's events together.
- **Track-wide timing edits:** the row-held editor applies the complete encoder detent movement,
  rather than losing movement when several detents arrive together.
- **Gate-length editing for T tracks (T1–T24):** drum steps can carry gate lengths; recorded MIDI
  notes preserve their held duration on these tracks. Gate capture is only applied to accepted
  drum hits.
- **STEP gate-span display:** T-track gate spans are shown in the STEP grid.
- **Step audition:** push SELECT while editing a step to audition the edited note/CC.
- **Drum note mapping:** use BROWSER > Note Map to assign drum-track notes from a selected root.
- **Track rotation:** rotate a track's step sequence without flattening or discarding hidden step
  data. Rotation is designed to remain safe under full step-pool pressure; regression tests cover
  destination ordering and preservation of step fields.
- **Held-step editing:** the STEP controls support the revised held-step workflow while keeping
  the velocity and knob-page display visible.
- **Track note transpose:** track-note transpose is available in STEP mode and the PATTERN/SONG
  track workflow; it is deliberately kept out of unrelated views.

### MIDI recording, arming and transport

- **Manual track arming:** use REC with a track row button in MUTE/PATTERN track views to arm a
  specific track. Repeat the gesture to disarm it. The selected track and its MIDI assignment are
  shown in the interface; manual arming is a live session choice, not a saved project setting.
- **MIDI Auto In:** a configurable single input channel can be used as the automatic MIDI input
  channel. When a track is armed, incoming data on the selected Auto In channel is routed to the
  armed track's assigned output channel.
- **Count-in:** REC + PLAY starts a three-beat count-in before recording. Incoming MIDI can also
  initiate the armed recording/count-in flow.
- **Pattern start position:** choose the start bar for a pattern in PATTERN/SONG; the display labels
  the selected position as a bar. Resuming transport preserves the current step.
- **Track note clearing:** SHIFT + ALT + track clears that track's notes without resetting its
  configured length.
- **Pattern track transpose:** holding a track in PATTERN/SONG provides the track-note transpose
  workflow.

### MUTE / pattern management

- **Per-pattern mute states:** track mute states are stored per pattern, so changing patterns
  restores their respective mute configurations.
- **Track and pattern copy gestures:** copy a track's step data to another track, or copy a pattern
  to another pattern, using the MUTE grid's hold-and-destination gestures. Track copying uses an
  atomic sparse copy operation.
- **Pattern colour editing:** pattern colours can be edited directly from MUTE mode.
- **Queued mute changes:** pending mute flips are associated with the pattern in which they were
  made.
- **Live feedback:** MUTE mode shows live CC values for knob sections and the selected/armed
  track's assignment information.
- **Mute LED feedback:** muted tracks remain dimly coloured; genuinely empty tracks stay dark,
  while armed empty tracks remain visibly indicated.
- **32-track palette:** MUTE mode uses the revised 32-colour palette, arranged as four rows of
  eight tracks with deliberately spaced hues.
- **STEP colour consistency:** STEP lanes use the same 32-track palette as MUTE mode, so each
  track keeps its colour when switching views.
- **MUTE-to-STEP focus:** hold the third row button from the top and tap a track pad in MUTE mode
  to switch to STEP with that track at the top of the visible lanes. This navigation does not
  change the active STEP knob bank or its saved view.

### Pattern knob banks and interface changes

- **Pattern knob banks:** pattern-control knob values are stored by MIDI channel and CC, with
  configurable bank limits and safe defaults for existing saves. Long-press preview behaviour
  exposes the current assignments without changing them.
- **Track assignment preview:** held-track feedback shows assigned note/channel and live CC values;
  manual arming can be toggled off again.
- **MUTE copy timing:** copy gestures require a live hold, and pattern launch is deferred so a
  tap can be distinguished from a copy gesture.
- **STEP/SONG view navigation:** existing STEP mode controls are retained while the song editor,
  track levels and track views are navigated.

### Firmware footprint and USB / DAW scope

- **Removed unused modules:** the Paint mode and its storage/compaction support were removed.
  The MCU/HUI DAW-surface implementation and the separate ORC host-mode implementation were also
  removed from this fork's firmware build.
- **FL Studio compatibility remains:** the dedicated FL Studio compatibility mode is retained;
  removing the separate host/MCU/HUI modules does not remove the stock-Fire FL Studio identity.
- **Single sequencer USB MIDI interface:** the firmware build was simplified to the sequencer MIDI
  interface rather than the former multi-port DAW/host arrangement. The pinned TinyUSB dependency
  is retained as part of the USB implementation.

The firmware build is automated with GitHub Actions. The latest source commit and build status are
available from the [Actions page](https://github.com/massive8ty/fire-cfw-standalone-public/actions).

---

**The Akai Fire is now a standalone sequencer/controller/control surface, and includes:**

- internal clock with clock out and external sync

- patterns, assignments, and settings saved internally to the device memory

- completely standalone. give it power and you are immediately at the sequencer, ready to go, no boot animations or waiting

*step sequencer with 32 tracks*

- 24 drum (single note and/or cc per step) and 8 melodic tracks (expands capability to 4 notes per step). 

- each individual sequencer track can be send to any midi channel & note/cc by holding the MUTE button beside it and turning the encoders. 

- any sequencer track can be of any length from 1 to 128 steps, adjustable on the fly by pressing ALT+the desired last step for that row. tracks can stretch up to 8 pages in length if needed (use GRID + & - to move through pages)

- accents, probability, ratchets, step conditions: hold a step, then turn the knobs to adjust the likelihood that it will sound, ratcheting, and timing (knob 4, ±64/128 of a step, hold the pad then SHIFT for increments of 8). press the grey MODE while holding a pad for conditions, midi cc output, chords for melodic tracks, and gate length (knob 4, including TIE and SLIDE). accents can be adjusted by pressing SHIFT+step to cycle between strong, soft, and normal, or simply hold the pads down and adjust velocity via the select encoder.

- 4 independent view windows in the step sequencer via the grey MODE button, each with its own set of 4 mappable knobs

*melodic mode* 
(press NOTE) 
- the pads mimic the layout of bass guitar fretboard in standard tuning. the root note is set in chord mode's tiny piano display (see below). 
- turn the SELECT encoder to flip through midi channel it outputs on, SHIFT+turn SELECT encoder to flip through which of the 8 melodic tracks it is sending to.

*chord mode* 
(press NOTE twice)
- 8 chord pads on the bottom row play the chords, with a space above to save your own chords. 
- the root note, octave and inversions of the chords are shown/chosen via a tiny piano display in the 8 pads in upper lefthand corner. while holding SHIFT, these pads become the scale/mode selection
- the right half is taken up by four keyboards, each locked to the scale/mode/key. Each section (chords, keyboards 1, 2, 3, and 4) is able to be assigned its own midi channel via holding ALT and pressing whichever one you want to edit.

*drum mode* 
(press DRUM)
- 8 sixteen pad drum grids (four grids x 2 pages), each assignable to whatever midi channels and note ranges
- pressing the top MUTE button puts you into 16 levels, wherein the last pad you pressed is mapped to increasing velocities across its 4x4 pad grid. press again to get out. 
- mapping works the same as chord mode (ALT+press one of the associated pads)
- tapping DRUM gives TAP TEMPO


- automatically assigns notes played to the next empty sequencer track if record is enabled (this includes incoming midi)

- 4 banks of the four encoder knobs for both drum and note/chord modes, assignable in the menu to whatever you want them to send

*quantization* 
(first menu option when you press BROWSE, and defaults to on)
- anything played on or into the device while recording will follow your choice here, but there is no after-the-fact quantization 
- turning quantize off records the unquantized timing of notes and chords  with precision of 1/128th of a step

*32 pattern slots* 
- freely variable length for each 
- scroll through the list with PAT+ & PAT-. if the sequencer is playing, it will switch patterns at the end of the bar, regardless of how many steps are left. hold SHIFT and press PAT + or - to copy your current pattern to a new one.

*mute/solo/pattern-select mode(?)* 
- the left 32 pads represent each of the 32 tracks 
- each of the 32 pads on the right correspond to the 32 patterns. 
- mute/solo the tracks at as you please via the pads on the left, with timing options of immediately, on beat, or next bar available via the last MUTE button. 
- jump to any pattern (immediately with ALT or at the end of the bar) or string patterns together (hold PATTERN/SONG and press the pads you want to chain together, up to 16)
- I'm full open for a name change to something better here, but it's good fun no matter what it gets called

*song mode* 
- place however many patterns together along the top row, up to 16
- each of those is freely and easily switchable to another pattern via the two rows below it. 
- bottom left pad row controls how many bars a pattern plays for (up to 8)
- the pads along the bottom right are 8 save slots available for your songs. SHIFT+PATTERN/SONG turns song mode on and off

*fader mode*
(press PERFORMANCE) 
- reimagines the pad grid as a near-endless display of horizontal faders that can be scrolled through with the SELECT encoder 
- 16-step resolution on the pads and full resolution on the 4 encoders, which match the faders displayed at all times 
- send cc values to whatever cc number and channel you tell them. 
- add as many as you please, recolor, etc

*universal control surface mode* 
(press PERFORMANCE twice) 
- provides an initially blank slate that allows easy mapping of each of the fire's 64 pads and 4 MUTE buttons to whatever midi signal, whatever value, toggle/momentary, up to 8 pages deep with 4 banks of mappable knobs + the select encoder on each and every page 
- choose between absolute and two kinds of relative for each encoder's behavior 
- there's enough mappable space here to be whatever you need it to be at a given time across however many things you need it to be for, and it saves automatically just like everything else

*yadda yadda*
- a second midi port for daw/hardware control through MCU/HUI

- user's guide (auto-generated by Claude) 

- lots of info on the oled, plus a help/shortcuts section in the BROWSER menu

- good-quality, meaningful button LED/pad lighting all around

- easy installation and restore utilities, now for both Windows & Mac/Linux

- original Akai/FL firmware functionality available by holding BROWSER while plugging it in. The default boot mode for this can be adjusted in the menu.

Some possible defaults in here (displaying the line markers in the seq, for example) may be confusing, but everything can be turned off/adjusted in the menu. 

The device will show up to other things as FLAME. I tried to settle on a more esoteric name but eventually bowed to the immense weight of obviousness. I still have mixed feelings.


*A note here about some of the things one might find in addition*

My personal copy of this firmware gets updated pretty often at this point and some of the features I put in for myself will leak into the public release. An example is ORC mode, a menu option specific to the ORC project that allows the fire to be taken over and used as a remote, kind of like how FL Studio works with the original firmware. Poke around some and you will find neat things.

*Regarding my ORC project and its connection to this*

While both are standalone projects, the fire was initially decoded on its original firmware and used as a kind of screen/controller to interact with the ORC, a dedicated live instrument/ecosystem/problem-solver built for Linux that is designed to be used without a display. That complete decoding and handler for the original fire firmware is available in my profile here, as are a few other potentially useful resources along these lines. If you do make your own ORC device, the old behavior is available through the ORC mode in the menu. It still feels like the prototype it is/was, but it allows the use of two sequencers in tandem plus a bunch of specific control modes for the chord engine,synths, etc.

**I am genuinely proud of this and I hope that other people will find this helpful in some way.**


Everything after this was generated by Claude. I may go in and make edits where needed, but it has otherwise not been touched by human hands.
------------------------------



## Installing it

Download the zip from the [latest release](https://github.com/jamisonx-dev/fire-cfw-standalone-public/releases/latest)
and unzip it. Plug the Fire in with USB and close FL Studio or any other program using it. Then:

| On | Do |
|---|---|
| **Windows** | Double-click **`Install custom firmware.bat`**. The first time, Windows asks to allow a USB driver for the Fire's update mode: click Yes. (If it says "Windows protected your PC": More info, then Run anyway.) |
| **macOS** | Install dfu-util once (`brew install dfu-util`, from [Homebrew](https://brew.sh)). Then double-click **`Install custom firmware.command`** (the first time: right-click it, Open). Put the Fire into update mode by hand when it asks (below). |
| **Linux** | Install dfu-util once (`sudo apt install dfu-util` or your distro's package). Then run `sh "Install custom firmware.command"` in the unzipped folder. It asks for your password (dfu-util needs USB access). |

Before it writes anything, it backs up the Fire's whole memory and keeps Akai's original firmware as
`backups/ORIGINAL_Akai_firmware.bin`. **Restore original Akai firmware** (`.bat` / `.command`) puts that back.
Akai's bootloader is never written, so you can always get back in: unplug the Fire, hold **STEP + NOTE + DRUM +
PERFORM**, plug it back in (the Fire stays dark: that is update mode). On Windows and Linux the installer asks a
running Fire to switch to update mode by itself; on a Mac you do the button combo when it asks.

**Upgrading from an earlier version:** run Install again. It sees your saved patterns and asks: **K** keeps them (the
new firmware loads them), **F** erases them, **C** stops. Either way they are in the backup it just made.

The installer itself is unchanged since v0.39 (v0.39m, v0.47, v0.49, v0.49a, v0.49b and v0.49c swap the firmware file inside it; since v0.47 the zip
also holds `USER GUIDE.md`). How it was tested for
v0.39 (2026-11-13, on the author's Fire, from that release's files):
- **Windows 10:** install keeping patterns (found the Fire by itself, as "FLAME" and as v0.29b's "ORC FW seq"); restore
  Akai's original (the chip read back byte for byte equal to the original); a fresh install on Akai's firmware (the
  firmware read back equal to the release file); restoring a backup.
- **Linux (Raspberry Pi OS):** install keeping patterns, restoring a backup, with another program using the Fire's port
  at the same time.
- **macOS: not tested** (no Mac here yet). It runs the same script as Linux; if you try it, please say how it went.
- **Upgrading v0.29b -> v0.39, keeping patterns:** a Fire holding patterns that v0.29b saved was updated to v0.29b and
  then to v0.39 with K. Read off the running Fire before and after, every step, pattern, track length and setting was
  identical (the two settings bytes v0.39 adds start at their defaults).

The scripts are in [`installer/`](installer/) if you want to read them first (plain text).

## What's new in v0.49c (2026-12-14, since v0.49b)

- **STEP works in the song editor** ([issue 7](https://github.com/jamisonx-dev/fire-cfw-standalone-public/issues/7)):
  the song editor (PATTERN/SONG twice) counts as STEP mode, so pressing STEP there did nothing. Now STEP
  takes you to the steps, and STEP again opens the track levels, as from any other view.
- Nothing else changed. Patterns and settings carry over as they are.

## What's new in v0.49b (2026-12-12, since v0.49a)

- **Host mode** (BROWSER > Host mode; called "ORC mode" before) now speaks **Akai's own Fire protocol** on a
  **third USB port** named `FL STUDIO FIRE` (Linux: `FLAME FL STUDIO FIRE`; Windows 10: `MIDIIN3 (FLAME)` /
  `MIDIOUT3 (FLAME)`). Software written for a stock Fire can drive the pads, buttons, knobs, screen and lights, while
  **the Fire's own sequencer keeps playing underneath** on port 1. SHIFT + BROWSER comes back. Ports 1 and 2 are
  unchanged. FL Studio on port 3 has not been tried yet; **FL Studio mode** (BROWSER > Start as) still makes the whole
  Fire a stock one.
- **PERFORM, NOTE and STEP reopen the view you left them on.** PERFORM goes round FADERS -> UNIVERSAL -> the DAW page
  (when the host defined one), and another mode button leaves it. NOTE remembers NOTE or CHORD, and STEP remembers the
  steps or the track levels.
- **DAW mode:** PERFORM flips between the fader view and the button view.
- **NOTE mode:** SELECT picks the track again (M1-M8), and ALT + SELECT picks its MIDI channel (as in DRUM and CHORD).
- **CHORD mode:** the octave pads are cyan, brighter the further you went.
- Two button lights that flickered (some lights were written twice per repaint) are fixed.
- For anyone running the ORC (the author's Raspberry Pi rig): host mode's old SysEx presses (`22` / `23`) are gone, so
  the ORC needs its matching update (hello version 10).
- Patterns and settings carry over as they are.

## What's new in v0.49a (2026-12-11, since v0.49)

- **Holding is looking** ([issue 6](https://github.com/jamisonx-dev/fire-cfw-standalone-public/issues/6)): hold a
  mute button to see a track's channel / note, or a lit step to see its ratchet / chance / note, and let go without
  turning anything: nothing happens now. Before, letting go muted the track or erased the step. A row button or
  step held **0.4 s or longer** counts as a look; a quick tap still mutes / turns the step off, exactly as before.
  FADERS rows follow the same rule (a long hold no longer adds a fader or re-sends its level).
- Nothing else changed. Patterns and settings carry over as they are.

## What's new in v0.49 (2026-12-07, since v0.47; v0.48 was not released on its own)

- **REC records what you play** (NOTE and CHORD pads, and MIDI in): a recorded note sounds for as long as you held it,
  not one step. Gate, TIE and SLIDE now only shape steps you place by hand.
- **BROWSER > Quantize** (the first row, one switch for everything, drums included): **on** (out of the box) = a
  recorded note starts on its step, as before; **off** = it starts where you played it. It only affects what is being
  recorded; what is already in a pattern stays as it is.
- **UNIVERSAL** ([issue 5](https://github.com/jamisonx-dev/fire-cfw-standalone-public/issues/5)): two **relative** knob
  types for DAW lists and endless parameters (**rel 64+-** = 65 up / 63 down, and **rel 2s comp** = 1 up / 127 down);
  **SELECT** can be a knob of the page (ALT + turn SELECT to set it up); the **4 mute buttons** can be mapped like pads
  (ALT + press one); changing page shows the page number big.
- **CHORD mode** = 4 one-row keyboards again. **ALT + tap** a keyboard or a chord pad picks it and it stays picked after
  ALT is let go: SELECT = its channel, GRID = its octave, push SELECT = done. DRUM's ALT + tap a group works the same way.
- **SHIFT + DRUM = tap tempo** (DRUM pressed again does nothing for now).
- A melodic step now takes 11 bytes of step memory (8 before), a drum step 5 (4 before), so a full pattern holds a few
  fewer steps. Patterns and settings from v0.47 load unchanged.

Every control: `USER GUIDE.md` in the zip, or [`fw/fireseq/USER_GUIDE.md`](https://github.com/jamisonx-dev/fire-cfw-standalone-public/blob/main/fw/fireseq/USER_GUIDE.md).

## What's new in v0.47 (2026-12-02, since v0.39m)

- **Faster track moves:** hold STEP + turn SELECT = 4 tracks a click; hold STEP + push SELECT = jump between T1 and M1.
  STEP's 4 knob banks are now **track bookmarks** (T1 / T5 / M1 / M5 to start): KNOB MODE jumps there, and the bank
  remembers wherever you scroll to.
- **CHORD mode** (NOTE pressed again): left half = a piano (picks the root; SHIFT + piano = the scale), octave and
  inversion pads, 8 chord slots and a row of one-press chords from the scale; right half = two 2-row keyboards in the
  scale. Chords, keyboard 1 and keyboard 2 can each go to their own track / channel (the mute buttons pick which one
  SELECT and GRID change: 1 all, 2 chords, 3 keyboard 1, 4 keyboard 2).
- **4-note chords** in melodic steps and chord slots.
- **NOTE mode** = a bass-guitar layout from the key's root. SELECT changes the MIDI channel, ALT + SELECT the track.
- **PATTERN/SONG = the launcher:** tracks on the left (tap = mute, SHIFT = solo, ALT = choke groups), the 32 patterns
  on the right (tap = switch at the end of the bar, ALT = switch now and keep the position, hold PATTERN/SONG + tap
  patterns = a looping chain of up to 16). Mute button 1 = clear all mutes / solos and back, 2 = mute all and back.
- **8 songs** (PATTERN/SONG again = the song editor; its bottom pads 9-16 pick the song). Your old song is song 1.
- **DRUM mode:** 8 pad groups (GRID pages them); DRUM pressed again or SHIFT + DRUM = tap tempo.
- **Accent mode:** SHIFT + STEP.
- **Clear a track in this pattern:** hold its mute button + ALT (ALT blinks while you hold it; SHIFT + REC undoes it).
- **Pad velocity:** a setting (BROWSER > Playing) and a knob function, for pads that feel stiff.
- **FL Studio mode** (BROWSER > Start as): the Fire shows up as a stock FL Studio Fire, so FL's own script drives it.
- More free memory (RAM and flash), so the firmware has room to grow.
- Removed: the hold-NOTE key page and the NOTE layouts (CHORD mode does that now), the MPC remote page.

Every control: `USER GUIDE.md` in the zip, or [`fw/fireseq/USER_GUIDE.md`](https://github.com/jamisonx-dev/fire-cfw-standalone-public/blob/main/fw/fireseq/USER_GUIDE.md).

## What's new in v0.39m (2026-11-30)

- **REC records notes from outside** ([issue 3](https://github.com/jamisonx-dev/fire-cfw-standalone-public/issues/3)).
  Until now FLAME ignored every incoming note, so REC only recorded the Fire's own pads. Now, with REC on and the
  sequencer playing, notes arriving on `FLAME seq` (a keyboard, a pad controller, a DAW's MIDI track) are recorded at
  the nearest step, as if played on the pads:
  - a drum track already set to that note + channel gets it; out of the box T1-T16 are channel 10 with the usual GM drum
    notes, so a drum controller on channel 10 lands kick, snare, hats ... on their own tracks;
  - else the melodic track on that channel (M1-M8 = channels 1-8 by default) gets it as melody; notes played together
    become a chord (up to 3 notes);
  - else the first empty drum track takes that note and channel (the screen shows e.g. `rec>T5`).

  Velocity picks the level (soft / normal / accent). Nothing is echoed back, and the DAW port is never recorded.
  Details: USER_GUIDE, "MIDI". Settings and patterns from v0.39 load unchanged (the saved format did not change).
  Tested on the author's Fire by a script sending notes into the port (drums by note, a 3-note chord on one step,
  REC off = nothing recorded, undo); not yet with a hardware controller or a DAW by hand: reports welcome.

## What's new in v0.39 (since v0.29b)

- **New name: FLAME, and two USB MIDI ports.** `FLAME seq` is the sequencer (what "ORC FW seq" was); `FLAME DAW` is
  only for DAW mode. On Windows 10 they show as `FLAME` and `MIDIIN2 / MIDIOUT2 (FLAME)`.
- **DAW mode** (BROWSER > MCU/HUI/DAW): the Fire as a **Mackie Control** or **HUI** control surface for a DAW on a
  computer, no extra software: faders, mute / solo / arm / select for 8 tracks, transport, banking, the knobs as
  V-pots, track names on the screen. **Tested with REAPER (MCU). HUI has not been tried with Pro Tools or any HUI host
  yet**, and the other DAWs are untested: reports welcome.
- **BROWSER > About**: the version, the build and the last crash on record, on one screen. A photo of it is the best
  bug report.
- **One second view per mode button:** STEP twice = track levels, NOTE twice = UNIVERSAL (a general MIDI controller
  with 8 pages, stored on the Fire), DRUM twice = the MPC remote, PERFORM twice = the DAW page (only with the ORC).
- A more detailed crash record and many fixes (USER_GUIDE).
- **Removed:** the light shows (PLASMA, SPARKLE ... and the rest), the Pi VU bars and the ORC pads page, to free
  memory for DAW mode.
- **Only with the ORC** (the author's Raspberry Pi rig): ORC mode and the DAW page. Without it they stay out of the way.

Every control: [`fw/fireseq/USER_GUIDE.md`](fw/fireseq/USER_GUIDE.md).

## Reporting a bug

[Open an issue](https://github.com/jamisonx-dev/fire-cfw-standalone-public/issues/new/choose) and pick **Bug report**.
The most useful thing is a phone photo of **BROWSER > About** (the first screen): it holds the version, the build and
the last crash. Then say what you were doing. Any language is fine.

**Start here:**

| Document | For |
|---|---|
| [`fw/fireseq/USER_GUIDE.md`](fw/fireseq/USER_GUIDE.md) | Playing the sequencer: every control |
| [`FIRE_HARDWARE_MAP.md`](FIRE_HARDWARE_MAP.md) | The Fire's chip, pins, buttons, LEDs, knobs, screen, boot process |
| [`fw/DEVELOPER.md`](fw/DEVELOPER.md) | Building, flashing, recovery, code layout, storage format, tests |
| [`fw/VELOCITY_NOTES.md`](fw/VELOCITY_NOTES.md) | The unsolved pad-velocity investigation: what was tried, best next leads |

## Status (2026-12-14)

- **This release: v0.49c** (`ORCBUILD=5bf7afde`), built from this repo's source. The image is identical to the one
  running on the author's Fire except for its build id, and every test suite passes on this repo's files.
- **Checked on the author's Fire:** in the song editor, STEP goes to the steps and STEP again to the track levels (read
  back off the running Fire). Patterns and settings read back identical across the v0.49b -> v0.49c update.
- **Soak:** 1 hour with the sequencer playing and the controls pressed by a script (every mode), with the song-editor
  STEP check and a host-mode round in each of 17 cycles: no crash, no misread, the Fire never dropped off USB,
  longest main-loop pass 3.8 ms. Every step read back identical after it.
- **Not tested for this release:** the installer on macOS; FL Studio (or other Fire software) on the third port.

## Status (2026-12-13)

- **That release: v0.49b** (`ORCBUILD=56f82469`), built from this repo's source. The image is identical to the one
  running on the author's Fire except for its build id, and every test suite passes on this repo's files.
- **Checked on the author's Fire:** after the update the computer sees all three ports; host mode on and off, with
  presses arriving on port 3 as Akai's notes / CCs and none on port 1; the host's pad colours landing in the Fire's
  LED memory. Patterns read back identical across the v0.49a -> v0.49b update (670 steps).
- **Soak:** 1 hour with the sequencer playing and the controls pressed by a script (every mode), plus host mode
  switched on, used and switched off 18 times while the sequencer kept playing underneath (it kept sending its notes on
  port 1 every time): no crash, no misread, the Fire never dropped off USB, longest main-loop pass 3.9 ms. Every
  step read back identical after it.
- **Not tested for this release:** the installer on macOS; FL Studio (or other Fire software) on the new third port.

## Status (2026-12-11)

- **This release: v0.49a** (`ORCBUILD=94acfd82`), built from this repo's source. The image is identical to the one
  running on the author's Fire except for its build id, and every test suite passes on this repo's files.
- **Checked on the author's Fire:** a mute button held 0.7 s mutes nothing and a lit step held 0.7 s stays; held
  0.25 s, both still act as taps (pressed by a script through the Fire's own input code, read back off the Fire).
  Patterns and settings read back identical across the v0.49 -> v0.49a update (645 steps).
- **Soak:** 1 hour (on the same code, before only its version label changed) with its sequencer playing and the controls pressed by a script (every mode, plus the long
  holds): no crash, no misread, the Fire never dropped off USB, and the long holds changed nothing.
- **Not tested for this release:** the installer on macOS; holding by hand over a long session.

## Status (2026-12-07)

- **This release: v0.49** (`ORCBUILD=8ab696cc`), built from this repo's source. The image is identical to the one
  running on the author's Fire except for its build id, and every test suite passes on this repo's files.
- **Checked on the author's Fire:** recorded notes play back as long as they were held (within 1 ms) with Quantize on,
  and start where they were played (within 1.5 ms, drums too) with it off; a mapped mute button and SELECT send what
  the page says. Patterns and settings read back identical across the v0.47 -> v0.48 -> v0.49 updates (645 steps).
- **Soaks** (its own sequencer playing, the controls pressed by a script): 4 hours on v0.48, 2 hours on v0.49: no
  crash, no misread, the Fire never dropped off USB.
- **Not tested for this release:** the installer on macOS; a direct v0.47 -> v0.49 update (each step in between was);
  recording by hand over a long session.

## Status (2026-12-03)

- **This release: v0.47** (`ORCBUILD=4c92c59c`), built from this repo's source. The image is identical to the one
  running on the author's Fire except for its build id, and every test suite passes on this repo's files.
- **Soaks** (its own sequencer playing, the controls pressed by a script): 10 hours on v0.46, 4 hours on v0.47: no
  crash, no misread, the Fire never dropped off USB. Patterns and settings read back identical across every update
  from v0.39 to v0.47 (the installer's **K** path itself was last run for v0.39).
- One flash misread was COUNTED (not a crash: the Fire ran on) on v0.45 while it was being played; none on v0.46 or
  v0.47. Why the flash sometimes returns a wrong bit is still not known.

## Status (2026-11-30)

- **This release: v0.39m** (`ORCBUILD=57461d1f`), built from this repo's source = v0.39 + recording notes from outside
  (above). The image is identical to the one running on the author's Fire except for its build id.

## Status (2026-11-13)

- **That release: v0.39** (`ORCBUILD=e22dc97f`), built from this repo's source. Since v0.29b: see "What's new".
- **Soak:** 4 hours on the author's Fire (its own sequencer playing, the author playing it by hand on and off): no crash,
  no misread, the Fire never dropped off USB; the longest single pass of its main loop was 4.0 ms.
- **Crash reports survive unplugging** (new in v0.39): the last crash is kept in flash, so BROWSER > About still shows it
  after a power-off.
- Crashes: two in hands-on use on 2026-11-11 (v0.33) were traced to one wrong bit read from the chip's own flash at
  the start of the LED interrupt. Since then the firmware counts such a misread instead of crashing on it, uses more
  flash wait states and spends less time in that interrupt; none has been seen since on the author's Fire (hours of
  hands-on play since 2026-11-12, plus the soak above).
  Why the flash returned a wrong bit is not known.

## Status (2026-10-24)

- **Running on the Fire: v0.29** (`ORCBUILD=a4aa41a0`). Since v0.17: the ORC surface (the ORC paints the pads, SysEx
  pad events), knob banks + BROWSER pages, multi-mute, track volume faders (STEP again), tap tempo (ALT + STEP), a pad
  release hold-off against double hits, an MPC1000 remote (DRUM again), MIDI clock as CIN 0xF packets (USB hosts that
  dropped it now pass it), and in v0.29: **32 tracks** (T17-T24), **CC tracks**, **undo / redo** (SHIFT + REC), a
  **roller / looper** (hold KNOB MODE + pads), **16 levels** in DRUM mode, and **knob banks per section** (STEP / NOTE /
  DRUM / MPC remote). Every control: `fw/fireseq/USER_GUIDE.md`; code + tests: `fw/DEVELOPER.md`.
- No crash since the v0.17e watchpoint build (the 2026-10-13 one stays open, USER_GUIDE "Crashes").

## Status (2026-10-14)

- **Running on the Fire: v0.17b** (`ORCBUILD=9e1e92d5`): the sequencer + the BROWSER menu, light shows on the pads
  (the ORC's shows ported, TRACKS, PI VU bars from the Pi's audio, scrolling TEXT), picture-style OLED screens, a SysEx
  host protocol (`F0 7D 'ORC' ...`, commands 00-07, USER_GUIDE), a crash recorder that restarts the Fire itself and
  names the build / stack state of a crash, and the 2026-10-13 review fixes (each measured on the Fire with
  `fw/fireseq/fire_live_test.py`).
- **One crash seen on v0.17 (2026-10-13 22:09), not found yet:** a smashed return address while the PI VU bars ran
  (USER_GUIDE "Crashes"). v0.17b adds stack canaries + stack/build data to the record so the next one names itself.
- v0.12-v0.14 (2026-10-07): review fixes, faders on PERFORM, 32 patterns with colours. History below.

## Status (2026-10-06)

- **Running on the Fire:** v0.8 = sequencer (v0.7 features: 16 tracks x 128 steps with per-track lengths, 8 patterns,
  song mode, accents, swing, ratchets, probability, per-track notes/channels, MIDI clock in and out,
  auto-save, all confirmed by the owner) + live play (below).
- **v0.8 flashed 2026-10-06, not yet played:** live play. NOTE = fourths keyboard; DRUM = four 4x4
  grids, each with its own channel + note map (chromatic / MPC), for the ORC, MPC1000, SP-404 etc.;
  REC records hits into the pattern. Fixed velocity 100, SHIFT = 127. Pad velocity still open (best route: ST-Link reading Akai's ADC store live, see `fw/VELOCITY_NOTES.md`).
- **v0.9 flashed 2026-10-06, not yet played:** 24 tracks = T1-T16 drum + M1-M8 melodic (a note per
  step); NOTE mode plays/records a melodic track; per-step gate.
- **v0.10 flashed 2026-10-06:** sparse step storage (RAM ~49 -> ~31 KB of 64), smaller saves,
  moving around no longer triggers saves. the owner's saves converted and verified byte for byte on the
  Fire. Timing under saves MEASURED 2026-10-07 (180 BPM, the owner editing): no difference from a
  no-save control run (2.1% vs 2.3% of notes > 2 ms off their neighbours = the Pi's Python noise).
- **v0.11 flashed 2026-10-07:** parameter locks, conditions (A:B, 1st, FILL on PERFORM), TIE / SLIDE,
  chords (+ chord recording); two step-knob pages (KNOB MODE); self-describing save records.
  The Fire's own v0.10 -> v0.11 conversion verified on a readback: identical except the one step
  the owner had since set to SLIDE (P3 T3 s1). the owner: "This is awesome".
- **Hardware fully mapped and measured**, except pad velocity, knob touch and two unexplained pins.
- **Akai's firmware** can be put back from the Pi in about a minute (`fire_flash.sh stock`), verified
  against a full backup of the chip.

## How we got here (2026-10-05 / 06)

1. Dumped the chip through ST's update mode (button combo) and backed it up twice.
2. Looked inside: the chip (STM32F401RC), the flash layout, Akai's fonts and boot logos, the boot
   check (just an end marker, no checksum).
3. Found Akai's "reboot to update mode" SysEx (0x72): from then on, everything was done remotely.
4. Emulated Akai's firmware to map the pins and capture the screen's start-up sequence.
5. Built firmwares step by step: boomerang (boot path) -> hello (USB MIDI) -> oled (screen) ->
   probe (mapped every button, pad, knob and LED with the owner's help) -> the sequencer.

## What's in this repo (and what isn't)

This repo holds **only our own work**: `fw/` (firmware
source, test and measurement scripts) and these docs. The author's working folder also has
things that are deliberately **not** published (`.gitignore` is an allow-list):

- `fire_flash_v0.21_a.bin`, `_b.bin`, `optbytes.bin`, `otp.bin`: backups of the stock chip.
  **Akai's copyrighted code.** Also on the Pi in `~/fire_fw/`.
- `patterns_backup_v03.bin`: the pattern area before the v0.4 format change.
- `fire_fonts_and_logos.png`: the graphics stored in Akai's firmware.
- `tools/`: the emulator and analysis scripts that run Akai's firmware.

The USB stack (TinyUSB, MIT) is not vendored: see `fw/DEVELOPER.md` for fetching it.
