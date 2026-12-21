# 60-track MUTE and sequencer expansion — implementation scope

Target branch: `feature/mute-step-controls`

This document records the agreed next feature set. It is a specification and implementation checklist, not a claim that the features are already implemented.

## 1. Track model: 60 tracks

- Expand the sequencer from 32 to 60 tracks.
- Final logical inventory: 32 T tracks (T1–T32) and 28 M tracks (M1–M28).
- Keep existing track identities and data intact when migrating projects.
- Existing storage currently keeps T1–T16 at indices 0–15, M1–M8 at 16–23, and T17–T24 at 24–31. Do not simply change the existing constants: define an explicit, stable mapping for legacy indices and the new logical track order.
- Update every per-track array, loop bound, track lookup, MIDI routing path, display mapping, bitset, and save/load path.
- Audit all 32-bit track masks. A 60-track mask needs a 64-bit representation or a deliberate two-word representation; update all operations and serialization accordingly.
- Review the sparse step pool and per-pattern record size. Keep save-record limits and RAM limits explicit; reject writes safely rather than corrupting existing data.
- Add versioned migration for existing 32-track projects. Existing tracks must retain their notes, lengths, parameters, mute state and MIDI assignments; new tracks start empty with documented defaults.

## 2. MUTE pad layout

Use the 16 physical pad columns as follows. Within each track column, track numbering increases from the bottom pad to the top pad:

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
| 9 | M1–M4 |
| 10 | M5–M8 |
| 11 | M9–M12 |
| 12 | M13–M16 |
| 13 | M17–M20 |
| 14 | M21–M24 |
| 15 | M25–M28 |
| 16 | Patterns 1–4 (bottom to top) |

- Columns 1–15 are track columns; column 16 is exclusively the four pattern-launch pads.
- Each track column has four tracks, ordered bottom to top.
- Preserve existing pattern-launch actions and quantisation for the four visible pattern pads; confirm how the other existing patterns remain accessible elsewhere before removing their current MUTE launcher access.
- Update hit-testing, LED rendering, focus/track-copy gestures and display labels to this exact layout.
- Column 16 launches only Patterns 1–4. Do not add a pattern-bank selector to this MUTE column; retain access to Patterns 5–32 through the existing non-MUTE navigation elsewhere.
- Ensure there is no overlap between track pads and pattern pads.

## 3. Track colours

- Use 15 colours from the existing 16-colour FADER palette, in stock order: red, orange, amber, yellow, lime, green, mint, teal, cyan, sky, blue, indigo, purple, pink, magenta. White is not used for the 15 track columns.
- Assign one colour to each track column in order. All four tracks in a column share that column's colour. Column 1 starts red; column 13 is purple, column 14 is pink, and column 15 is magenta.
- The 15 column colours can be edited individually using the existing palette; a colour edit applies to all four tracks in that column.
- Add persistent per-column colour indices (0–14) to global settings with a version/init marker and safe migration.
- Gesture: press and hold a track pad first, then tap ALT to advance one colour or SHIFT to go back one colour. Wrap at both ends. The selected column's four tracks update together.
- Releasing the held track commits the column colour.
- Keep the existing ALT-first track-pad gesture for choke-group assignment unchanged.
- During colour selection, show the preview colour name in the top-right status area in place of BPM.
- Long-pressing a track in MUTE mode shows its column's assigned colour name.
- Use the column colour for all four tracks in MUTE and their corresponding STEP lanes.
- The palette order is exactly: Red → Orange → Amber → Yellow → Lime → Green → Mint → Teal → Cyan → Sky → Blue → Indigo → Purple → Pink → Magenta.

## 4. Same-colour exclusive playback groups

- Within the current pattern, tracks with the same assigned colour form a mutually exclusive group.
- Triggering an inactive track in a colour group queues the new track on and all other tracks of that colour off, using the existing MUTE quantisation setting (at once / next beat / next bar).
- Different columns/colours are independent.
- Group membership is evaluated independently per pattern; no cross-pattern muting.
- Tapping the currently active track still allows the user to mute it, leaving the group with no active track.
- Handle pending changes atomically at the same quantisation boundary. Do not implement this as unrelated per-track flips that can produce a transient overlap or inconsistent group state.
- Define and test behaviour when a group has multiple tracks already unmuted on migration or when colours are reassigned while tracks are playing.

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

- Preserve existing STEP, NOTE, DRUM, CHORD, PERFORMANCE/FADERS, pattern launch, mute, solo, choke-group, USB MIDI and TinyUSB behaviour.
- Do not alter the known-good TinyUSB dependency pin while implementing these features.
- Keep the existing MUTE-to-STEP focus mapping correct after the new layout is introduced.
- Reverse the STEP lane's vertical track order to match MUTE: the lowest logical track in the MUTE order is at the bottom and track numbering increases upwards.
- When the third MUTE/SOLO button is held and a track pad is pressed, jump to STEP focused on that track. Reorder the visible STEP lanes for this jump so the selected track occupies the bottom lane; place the other visible lanes above it in the same ascending MUTE track order. Do not change the underlying track identities or step data.
- STEP lane colour must be derived from the same persistent MUTE column-colour assignment, so a track displays the same colour in both modes.
- Update firmware version/build metadata and user guide only when implementation is complete.
- Do not describe a feature as implemented until source, automated tests/build, and (where hardware-dependent) device verification support that claim.

## 7. Suggested implementation sequence

1. Inventory all track-index, array, bitmask, storage, record and UI assumptions; add tests for legacy mapping.
2. Implement the 60-track storage/data model and project migration.
3. Update all track consumers and MIDI routing for the new model; build and run tests.
4. Implement the MUTE 15 track columns (four tracks per column) and the four pattern pads in column 16.
5. Implement the 15 stock-order column colours and persistent user colour assignment.
6. Implement atomic, quantised same-colour exclusive switching.
7. Implement cross-pattern track copying and undo.
8. Run host tests, firmware build, size/memory checks, migration tests and hardware smoke tests.

## 8. Acceptance checklist

- [ ] Existing projects load without losing any existing track data.
- [ ] T1–T24 and M1–M8 retain their existing identities and settings.
- [ ] T25–T32 and M9–M28 can be edited, saved, loaded and played.
- [ ] MUTE layout matches the agreed column mapping; column 16 contains only pattern pads 1–4.
- [ ] Each of the 15 track columns has its stock-order palette colour; column colours persist across reboot and pattern changes.
- [ ] Track-first ALT/SHIFT column-colour gestures work; ALT-first choke-group gesture remains intact.
- [ ] MUTE and STEP show the same assigned track colour.
- [ ] STEP vertical lane order matches MUTE (track order increases bottom-to-top).
- [ ] Third MUTE/SOLO button + track pad jumps to STEP with the selected track in the bottom lane and the other visible lanes above in MUTE order.
- [ ] Same-column colour-group switching is atomic and respects all three quantisation modes.
- [ ] Different colour groups and different patterns remain independent.
- [ ] Active track can be muted without forcing another group member on.
- [ ] Cross-pattern copy copies the correct source into the correct destination and is undoable.
- [ ] Same-pattern copying and all existing core modes still work.
- [ ] Existing save data migration, memory limits, pool limits and firmware build pass.
- [ ] USB MIDI enumerates and functions on hardware.
