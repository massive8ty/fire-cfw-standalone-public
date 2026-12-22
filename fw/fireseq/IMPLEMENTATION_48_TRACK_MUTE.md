# 56-track MUTE and sequencer expansion — implementation scope

Target branch: `feature/mute-step-controls`

This document records the agreed next feature set. It is a specification and implementation checklist, not a claim that the features are already implemented.

## 1. Track model: 60 tracks

- Expand the sequencer from 32 to 56 tracks.
- Final logical inventory: 32 T-type tracks (T1–T32) and 24 M-type tracks (M33–M56).
- Keep existing track identities and data intact when migrating projects.
- Existing storage currently keeps T1–T16 at indices 0–15, M1–M8 at 16–23, and T17–T24 at 24–31. Do not simply change the existing constants: define an explicit, stable mapping for legacy indices and the new logical track order.
- Update every per-track array, loop bound, track lookup, MIDI routing path, display mapping, bitset, and save/load path.
- Audit all 32-bit track masks. A 56-track mask needs a 64-bit representation or a deliberate two-word representation; update all operations and serialization accordingly.
- Review the sparse step pool and per-pattern record size. Keep save-record limits and RAM limits explicit; reject writes safely rather than corrupting existing data.
- Add versioned migration for existing 32-track projects. Existing tracks must retain their notes, lengths, parameters, mute state and MIDI assignments; new tracks start empty with documented defaults.

## 2. MUTE pad layout

Use the Akai Fire's physical 4-row × 16-column pad matrix. Within each track column, track numbering increases from the bottom pad to the top pad:

| Physical column | Bottom → top |
|---|---|
| 1 | T1–T4 |
| 2 | T5–T8 |
| 3 | T9–T12 |
| 4 | T13–T16 |
| 5 | T17–T20 |
| 6 | T21–T24 |
| 7 | T25–T28 |
| 8 | T29–T32 |
| 9 | M33–M36 |
| 10 | M37–M40 |
| 11 | M41–M44 |
| 12 | M45–M48 |
| 13 | M49–M52 |
| 14 | M53–M56 |
| 15 (right-hand pair, left) | Patterns 1, 3, 5, 7 (bottom to top) |
| 16 (right-hand pair, right) | Patterns 2, 4, 6, 8 (bottom to top) |

- Columns 1–14 are track columns; columns 15–16 are the eight pattern-launch pads.
- Pattern pads are numbered by row from bottom to top: bottom row 1–2, next row 3–4, next row 5–6, top row 7–8.
- Patterns 1–8 are directly available in MUTE. Patterns 9–32 remain accessible by holding ALT and pressing GRID left/right to scroll the visible group of eight patterns. Preserve existing non-MUTE pattern navigation as well.
- Update hit-testing, LED rendering, focus/track-copy gestures and display labels to this exact layout.
- Ensure no overlap between track pads and pattern pads.

## 3. Track colours

Use exactly these 14 fixed column colours, in this order:

| Track column | Tracks | Colour |
|---:|---|---|
| 1 | T1–T4 | Red |
| 2 | T5–T8 | Orange |
| 3 | T9–T12 | Yellow |
| 4 | T13–T16 | White |
| 5 | T17–T20 | Lime |
| 6 | T21–T24 | Green |
| 7 | T25–T28 | Mint |
| 8 | T29–T32 | Cyan |
| 9 | M33–M36 | Purple |
| 10 | M37–M40 | Pink |
| 11 | M41–M44 | Indigo |
| 12 | M45–M48 | Magenta |
| 13 | M49–M52 | Sky |
| 14 | M53–M56 | Blue |

- All four tracks in a column share its fixed colour across all patterns.
- These colour assignments are fixed; remove MUTE-mode SHIFT/ALT colour reassignment gestures.
- STEP lanes inherit the same column colour.
- Persist the 14 column colour assignments in global settings with a safe init/migration marker. Do not allow per-pattern colour variations.

## 4. Exclusive playback and STACK mode

- By default, the four tracks in each colour column form a mutually exclusive playback group within each pattern.
- Triggering a different non-STACK track in that column queues it on and the other non-STACK tracks in that column off, using the existing fourth MUTE/SOLO button's quantisation setting (at once / next beat / next bar).
- Different columns are independent. Pattern playback state remains independent per pattern.
- Tapping the currently active non-STACK track still allows it to be muted, leaving no non-STACK track active in that column.
- Repurpose the existing choke mode as STACK mode; rename all user-facing labels and relevant identifiers/comments where safe.
- Preserve the existing ALT + pad selection workflow to toggle a track's STACK membership.
- STACK membership is global per track, not per pattern, and persists across patterns and reboot.
- A STACK track can play simultaneously with any non-STACK track in its own colour column and with other STACK tracks in that column. Non-STACK tracks remain mutually exclusive with each other.
- STACK assignments do not change the track's colour or column.
- Apply pending non-STACK group changes atomically at the configured quantisation boundary; avoid transient overlap or inconsistent group state.
- Define and test migration behaviour for existing choke assignments: preserve existing track relationships where semantically possible, and document any unavoidable conversion.

## 5. Cross-pattern track copying

Add a MUTE-mode gesture while preserving same-pattern track copying:

1. Hold a source track pad in the source pattern.
2. While still holding the source, tap a pattern pad to select the destination pattern.
3. Keep holding the source track and tap a destination track pad.
4. Copy the source track's pattern-specific content to the destination track in the destination pattern.

Copy:
- Step data and all per-step attributes.
- Track length.
- Pattern-specific track settings, where such settings exist.

Do not unintentionally copy global settings (e.g. track colour, MIDI channel, global track configuration) unless explicitly defined as part of the copy contract. Source pattern remains unchanged. Destination track is overwritten. Make the operation undoable and ensure pool-capacity failure leaves the destination unchanged. Preserve the current same-pattern track-copy gesture.

## 6. Compatibility and safety requirements

- Preserve existing STEP, NOTE, DRUM, CHORD, PERFORMANCE/FADERS, pattern launch, mute, solo, STACK mode, USB MIDI and TinyUSB behaviour.
- Do not alter the known-good TinyUSB dependency pin while implementing these features.
- Keep the existing MUTE-to-STEP focus mapping correct after the new layout is introduced.
- Reverse the STEP lane's vertical track order to match MUTE: the lowest logical track in the MUTE order is at the bottom and track numbering increases upwards.
- When the third MUTE/SOLO button is held and a track pad is pressed, jump to STEP focused on that track. Reorder the visible STEP lanes for this jump so the selected track occupies the bottom lane; place the other visible lanes above it in the same ascending MUTE track order. Do not change the underlying track identities or step data.
- STEP lane colour must be derived from the same persistent MUTE column-colour assignment, so a track displays the same colour in both modes.
- Update firmware version/build metadata and user guide only when implementation is complete.
- Do not describe a feature as implemented until source, automated tests/build, and (where hardware-dependent) device verification support that claim.

## 7. Suggested implementation sequence

1. Inventory all track-index, array, bitmask, storage, record and UI assumptions; add tests for legacy mapping.
2. Implement the 56-track storage/data model and project migration.
3. Update all track consumers and MIDI routing for the new model; build and run tests.
4. Implement the MUTE 14 track columns (four tracks per column) and eight pattern pads in columns 15–16, including ALT + GRID left/right pattern-bank scrolling.
5. Implement the 14 fixed column colours and persistence.
6. Implement atomic, quantised exclusive switching and global STACK membership.
7. Implement cross-pattern track copying and undo.
8. Run host tests, firmware build, size/memory checks, migration tests and hardware smoke tests.

## 8. Acceptance checklist

- [ ] Existing projects load without losing any existing track data.
- [ ] All existing tracks retain their identities and settings through migration.
- [ ] T25–T32 and M33–M56 can be edited, saved, loaded and played.
- [ ] MUTE layout matches the 14 track-column / 2 pattern-column mapping; pattern pads 1–8 are bottom-up row ordered.
- [ ] Each of the 14 track columns has its specified fixed colour; colours persist across reboot and patterns.
- [ ] MUTE has no colour-reassignment gesture; ALT + pad toggles global STACK membership.
- [ ] MUTE and STEP show the same assigned track colour.
- [ ] STEP vertical lane order matches MUTE (track order increases bottom-to-top).
- [ ] Third MUTE/SOLO button + track pad jumps to STEP with the selected track in the bottom lane and the other visible lanes above in MUTE order.
- [ ] Non-STACK exclusive switching is atomic and respects all three quantisation modes; STACK tracks layer independently.
- [ ] Different columns and patterns remain independent; STACK membership is global across patterns.
- [ ] Active track can be muted without forcing another group member on.
- [ ] Cross-pattern copy copies the correct source into the correct destination and is undoable.
- [ ] Same-pattern copying and all existing core modes still work.
- [ ] Existing save data migration, memory limits, pool limits and firmware build pass.
- [ ] USB MIDI enumerates and functions on hardware.
