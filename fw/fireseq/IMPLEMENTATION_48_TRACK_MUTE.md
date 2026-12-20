# 48-track MUTE and sequencer expansion — implementation scope

Target branch: `feature/mute-step-controls`

This document records the agreed next feature set. It is a specification and implementation checklist, not a claim that the features are already implemented.

## 1. Track model: 48 tracks

- Expand the sequencer from 32 to 48 tracks.
- Final logical inventory: 36 T tracks (T1–T36) and 12 M tracks (M1–M12).
- Keep existing track identities and data intact when migrating projects.
- Existing storage currently keeps T1–T16 at indices 0–15, M1–M8 at 16–23, and T17–T24 at 24–31. Do not simply change the existing constants: define an explicit, stable mapping for legacy indices and the new logical track order.
- Update every per-track array, loop bound, track lookup, MIDI routing path, display mapping, bitset, and save/load path.
- Audit all 32-bit track masks. A 48-track mask needs a 64-bit representation or a deliberate two-word representation; update all operations and serialization accordingly.
- Review the sparse step pool and per-pattern record size. Keep save-record limits and RAM limits explicit; reject writes safely rather than corrupting existing data.
- Add versioned migration for existing 32-track projects. Existing tracks must retain their notes, lengths, parameters, mute state and MIDI assignments; new tracks start empty with documented defaults.

## 2. MUTE pad layout

Use the left 12 columns of the four pad rows for tracks, and the rightmost four columns for the pattern launcher:

| Physical row | Track pads, left 12 columns |
|---|---|
| Top | M1–M12 |
| Third | T25–T36 |
| Second | T13–T24 |
| Bottom | T1–T12 |

- Rightmost 4×4 block remains patterns 1–16.
- Preserve existing pattern-launch actions and quantisation.
- Update hit-testing, LED rendering, focus/track-copy gestures and display labels to this exact layout.
- Ensure there is no overlap between track pads and pattern pads.

## 3. Track colours

- All 48 tracks default to orange.
- Reuse the existing 16-colour FADER palette and its names; do not introduce a separate 32-track palette.
- Add persistent per-track colour indices (0–15) to global settings with a version/init marker and safe migration.
- Gesture: press and hold a track pad first, then tap ALT to advance one colour or SHIFT to go back one colour. Wrap at both ends.
- Releasing the held track commits the selected colour.
- Keep the existing ALT-first track-pad gesture for choke-group assignment unchanged.
- During colour selection, show the preview colour name in the top-right status area in place of BPM.
- Long-pressing a track in MUTE mode shows its assigned colour name.
- Use the assigned colour for that track in MUTE and its STEP lane.

## 4. Same-colour exclusive playback groups

- Within the current pattern, tracks with the same assigned colour form a mutually exclusive group.
- Triggering an inactive track in a colour group queues the new track on and all other tracks of that colour off, using the existing MUTE quantisation setting (at once / next beat / next bar).
- Different colours are independent.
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
- Update firmware version/build metadata and user guide only when implementation is complete.
- Do not describe a feature as implemented until source, automated tests/build, and (where hardware-dependent) device verification support that claim.

## 7. Suggested implementation sequence

1. Inventory all track-index, array, bitmask, storage, record and UI assumptions; add tests for legacy mapping.
2. Implement the 48-track storage/data model and project migration.
3. Update all track consumers and MIDI routing for the new model; build and run tests.
4. Implement the MUTE 12+12+12+12 layout with the 4×4 pattern block.
5. Implement orange defaults and persistent user colour assignment.
6. Implement atomic, quantised same-colour exclusive switching.
7. Implement cross-pattern track copying and undo.
8. Run host tests, firmware build, size/memory checks, migration tests and hardware smoke tests.

## 8. Acceptance checklist

- [ ] Existing projects load without losing any existing track data.
- [ ] T1–T24 and M1–M8 retain their existing identities and settings.
- [ ] T25–T36 and M9–M12 can be edited, saved, loaded and played.
- [ ] MUTE layout matches the agreed row mapping; patterns occupy only the rightmost 4×4 block.
- [ ] All tracks default to orange and custom colours persist across reboot and pattern changes.
- [ ] Track-first ALT/SHIFT colour gestures work; ALT-first choke-group gesture remains intact.
- [ ] MUTE and STEP show the same assigned track colour.
- [ ] Same-colour group switching is atomic and respects all three quantisation modes.
- [ ] Different colour groups and different patterns remain independent.
- [ ] Active track can be muted without forcing another group member on.
- [ ] Cross-pattern copy copies the correct source into the correct destination and is undoable.
- [ ] Same-pattern copying and all existing core modes still work.
- [ ] Existing save data migration, memory limits, pool limits and firmware build pass.
- [ ] USB MIDI enumerates and functions on hardware.
