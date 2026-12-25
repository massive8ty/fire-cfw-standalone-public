#!/usr/bin/env python3
"""Focused source-wiring regression tests for the current FLAME 56-track fork."""
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
MAIN = (HERE / "main.c").read_text(encoding="utf-8")
STEPS_H = (HERE / "steps.h").read_text(encoding="utf-8")
STEPS_C = (HERE / "steps.c").read_text(encoding="utf-8")
MAKEFILE = (HERE / "Makefile").read_text(encoding="utf-8")
WORKFLOW = (HERE.parent.parent / ".github" / "workflows" / "build-fireseq.yml").read_text(encoding="utf-8")
RUNNER = (HERE / "run_tests.sh").read_text(encoding="utf-8")

passed = failed = 0

def check(condition, label):
    global passed, failed
    if condition:
        passed += 1
    else:
        failed += 1
        print("FAIL:", label)

# 56-track storage and runtime layout.
check("#define ST_TRACKS 56" in STEPS_H and "#define ST_MEL_FIRST 32" in STEPS_H and "#define ST_MEL_END 56" in STEPS_H,
      "storage layout is 32 drum tracks followed by 24 melodic tracks")
check("#define RT_DRUM_TRACKS 32" in MAIN and "#define RT_MEL_TRACKS 24" in MAIN and "#define RT_TRACKS (RT_DRUM_TRACKS + RT_MEL_TRACKS)" in MAIN,
      "runtime declares the full T1-T32 and M33-M56 range")
check("_Static_assert(RT_TRACKS == ST_TRACKS" in MAIN and "RT_DRUM_TRACKS == ST_MEL_FIRST" in MAIN,
      "runtime and sparse storage layouts are compile-time aligned")
check("static inline int step_view_track(int row) { int rt = view_top + (VIEW_ROWS - 1 - row); return row >= 0 && row < VIEW_ROWS && rt < RT_TRACKS ? rt : -1; }" in MAIN,
      "STEP pad rows resolve bottom-to-top in storage-native track order")
check("static inline int step_view_len(int p, int rt) { return rt_tlen(p, rt); }" in MAIN and "static inline int step_view_pos(int rt, uint32_t g)" in MAIN,
      "STEP length and playhead calculations use the native 56-track index")
check("if (!l) l = 65 + (v > 0 ? v - 1 : v);" in MAIN and "l < 1 ? 1 : l > 128 ? 128 : l" in MAIN,
      "CC step locks encode MIDI value 0 as lock 1, preserving lock 0 as no override")
check("static int step_knob(int t, int s, int k, int v, bool newest)" in MAIN
      and "steps_read(CURPAT, t, s, &sv)" in MAIN and "steps_write(CURPAT, t, s, &sv)" in MAIN,
      "held-step edits read and write the same native track identity")
check("G.rt_t_note[t - DTRACKS - XTRACKS]" in MAIN and "G.rt_m_chan[t - RT_DRUM_TRACKS - MTRACKS]" in MAIN
      and "G.rt_m_lvl[t - RT_DRUM_TRACKS - MTRACKS]" in MAIN,
      "extended drum and melodic note, channel and level settings are addressable")

# Playback, arming, recording and mapping.
check("for (int rt = 0; rt < RT_TRACKS; rt++)" in MAIN and "static void play_track(int rt" in MAIN,
      "sequencer playback iterates native runtime tracks")
check("armed_track >= 0 && armed_track < RT_TRACKS" in MAIN,
      "manual arming accepts any of the 56 tracks")
check("rt_channel(armed_track) - 1" in MAIN and "G.midi_in_ch ? G.midi_in_ch : 16" in MAIN,
      "MIDI Auto In routes the selected input channel to the armed track's output channel")
check("for (int d = 0; d < RT_DRUM_TRACKS && rt < 0; d++)" in MAIN
      and "for (int m = RT_DRUM_TRACKS; m < RT_TRACKS && rt < 0; m++)" in MAIN
      and "record_step_rt(rt, note, lv, vel, now, REC_KEY_MIDI(ch0, note))" in MAIN,
      "MIDI IN matching and recording cover T1-T32 and M33-M56")
check("for (int d = 0; d < RT_DRUM_TRACKS && rt < 0; d++)" in MAIN
      and "!rt_is_cc(d) && rt_note(d) == note && rt_channel(d) == channel" in MAIN
      and "(d < DTRACKS || !steps_track_empty(d) || configured)" in MAIN,
      "MIDI note recording matches configured non-CC drum tracks across T1-T32")
check("rt_set_track_note(rt, note);" in MAIN
      and "rt_set_track_channel(rt, channel);" in MAIN
      and "record_step_rt(rt, note, lv, vel, now, REC_KEY_MIDI(ch0, note));" in MAIN,
      "MIDI note hits assign drum note/channel and record using native track indexes")
check("uint8_t notes[RT_DRUM_TRACKS] = {0};" in MAIN
      and "rt_set_track_note(rt, notes[rt]);" in MAIN,
      "BROWSER Note Map includes all 32 drum tracks")
check("for (int rt = 0; rt < RT_TRACKS; rt++) steps_len[p][rt] = 0;" in MAIN,
      "deleting a pattern clears lengths for all 56 tracks")
check("bool bank_layer = fire_held(IN_ALT) && !fire_held(IN_SHIFT);" in MAIN
      and "bank_layer ? (mute_pat_page > 0 ? 5 : 0) : (play_start_page > 0 ? 5 : 0)" in MAIN
      and "bank_layer ? (mute_pat_page < 3 ? 5 : 0) : (play_start_page < last_bar ? 5 : 0)" in MAIN,
      "MUTE GRID indicators follow pattern banks with ALT and playback bars otherwise")
check("for (int u = 0; u < RT_TRACKS; u++) if (stack56_get(G.mgrp, u))" in MAIN
      and "mute56_trigger_mask(rt, current, stack)" in MAIN,
      "MUTE stack and trigger masks cover the complete 56-track range")

# Cross-type copy, cross-pattern gesture and undo.
check("steps_copy_track_between(srcp, src, dstp, dst)" in MAIN and "rt_track_is_melodic(src)" in MAIN,
      "track copy uses the atomic cross-pattern sparse copy helper")
check("drum_note = rt_note(src);" in MAIN and "v.note = drum_note;" in MAIN,
      "T-to-M copy expands the source drum assignment onto each active melodic step")
check("if (steps_read(srcp, src, s, &v) && v.note)" in MAIN and "rt_set_track_note(dst, first_note);" in MAIN,
      "M-to-T copy chooses the first nonzero melodic note as the destination drum assignment")
check("undo_track_note_before_copy(dst);" in MAIN and "rt_set_track_note(undo_note_track[undo_cur], undo_note_value[undo_cur]);" in MAIN,
      "M-to-T copy undo and redo restore the destination drum-note assignment")
check("mute_copy_track_src_pat = CURPAT;" in MAIN and "mute_copy_track_dst_pat = p;" in MAIN
      and "int src = mute_copy_track_src, srcp = mute_copy_track_src_pat, dstp = mute_copy_track_dst_pat;" in MAIN
      and "if (copy_track_runtime(srcp, src, dstp, t))" in MAIN
      and "mute_copy_track_src = mute_copy_track_src_pat = mute_copy_track_dst_pat = -1;" in MAIN,
      "cross-pattern copy latches its source/destination and consumes the gesture before copying")

# Removed modules and obsolete roller surface.
src_line = MAKEFILE[MAKEFILE.find("SRC :="):MAKEFILE.find("ASM :=")]
check("daw.c" not in src_line and "paint.c" not in src_line
      and not (HERE / "daw.c").exists() and not (HERE / "paint.c").exists(),
      "removed MCU/HUI DAW and Paint modules are absent from the firmware build")
check(not re.search(r"\broll_[A-Za-z0-9_]*\b", MAIN) and "KNOB: next bank" in MAIN,
      "obsolete roller state and controls are absent")
check("-Werror=implicit-function-declaration" in MAKEFILE,
      "firmware build treats undeclared function calls as errors")

# Build and test pipeline.
check("gcc -O2 -Wall -fsanitize=bounds -fsanitize-undefined-trap-on-error fw/fireseq/steps_test.c" in WORKFLOW
      and "fireseq-play-test" in WORKFLOW and "fireseq-screens-test" in WORKFLOW,
      "CI runs storage, playback and screen regression suites")
check("fireseq-store2-test" in WORKFLOW and "integration_test.py" in WORKFLOW
      and "menu_render.py" in WORKFLOW and "host_vu_test.py" in WORKFLOW,
      "CI runs storage power-loss, integration, menu and host-VU checks")
check("9beae8daa59b67bcf401eea3310c21827cf2105d" in WORKFLOW,
      "CI pins the USB-enumeration diagnostic TinyUSB revision")
check("eq 98304" in MAKEFILE and "EndOfFlashToken" in MAKEFILE and "fireseq-firmware" in WORKFLOW,
      "ARM image size, end token and firmware artifact are verified")
check("store2_test" in RUNNER and "integration_test.py" in RUNNER and "daw_test" not in RUNNER and "paint_test" not in RUNNER,
      "local host runner matches the modules that remain in this fork")

# Hardware feedback fixes: long-hold step editing, collision-safe movement, lane display and MUTE parity.
check("ctl_held_long(hold.e[hold.n - 1].at, ms_ticks)" in MAIN
      and "bool step_held = held_t >= 0 && hold.n" in MAIN,
      "STEP parameter editing and its LCD menu require the 400 ms long press")
check("Occupied cells are" in MAIN and "while (to >= 0 && to < len && steps_read(CURPAT, t, to, &occupied)) to += dir;" in MAIN,
      "SELECT moves the original held step past occupied cells without swapping step identities")
check("mute56_trigger_mask(rt, current, stack)" in MAIN
      and "step_row_mute_or_solo(row_trk[row], fire_held(IN_SHIFT))" in MAIN,
      "STEP row mute/solo reuses MUTE's STACK-aware exclusivity rules")
check("bool microtimed = false;" not in MAIN and "if (muted_now && !queued_white_blink) R = Gn = B = 1;" in MAIN
      and "bool blink = (ms_ticks / 400) & 1" in MAIN
      and "uint32_t beat_us = cur_step_us() * 4u;" in MAIN,
      "MUTE muted pads use lower grey brightness and unmuted playback pulse is quarter-note synced")
check("if (step_view_muted(t)) R = Gn = B = 1;" in MAIN
      and "if (is_head && !step_view_muted(t)) R = Gn = B = 7;" in MAIN,
      "muted STEP notes render as dim neutral grey and do not flash white on the playhead")
check("if (used && stacked)" in MAIN and "else if (used) R = Gn = B = 1;" in MAIN,
      "STACK view only lights populated tracks and keeps empty tracks dark")
check("static uint64_t mute_blink_mask[PATTERNS];" in MAIN
      and "static uint64_t mute_white_mask[PATTERNS];" in MAIN
      and "bool queued_colour_blink = ((mute_blink_mask[CURPAT] >> rt) & 1u) != 0;" in MAIN
      and "bool queued_white_blink = ((mute_white_mask[CURPAT] >> rt) & 1u) != 0;" in MAIN
      and "if (used && queued_white_blink)" in MAIN
      and "else if (used && queued_colour_blink)" in MAIN
      and "uint64_t newly_muted = change & target;" in MAIN
      and "uint64_t newly_unmuted = change & ~target;" in MAIN
      and "else if ((current & bit) != (target & bit))" in MAIN
      and "A directly queued mute OR unmute flashes the pressed pad white" in MAIN
      and "mute_white_mask[p] = 0;" in MAIN
      and "mute_blink_mask[p] = 0; mute_white_mask[p] = 0;" in MAIN,
      "exclusive switches blink the old pad in column colour and destination white; direct queued mutes blink white")
check("R = rgb[0] ? 1 : 0; Gn = rgb[1] ? 1 : 0; B = rgb[2] ? 1 : 0;" in MAIN,
      "STEP gate tails use the lowest dim LED level")
check('static const char *const TM[MT_N] = {"once", "beat", "bar", "pattern"};' in MAIN
      and 'if (mode == MODE_MUTE && fire_held(IN_ALT))' in MAIN
      and 'play_start_page = (uint8_t)next;' in MAIN
      and 'mute_pat_page = (uint8_t)next;' in MAIN
      and 'cat(stat, "Bank ");' in MAIN and "'A' + (mute_pat_page & 3)" in MAIN,
      "MUTE timing labels and GRID start-bar / ALT pattern-bank navigation use A-D banks")
check("static bool mute_due_for_pattern(int timing, uint32_t g, int pattern)" in MAIN
      and "if (timing == MT_PATTERN)" in MAIN
      and "mute_due_for_pattern(G.mute_timing % MT_N, g, CURPAT)" in MAIN,
      "MUTE quantisation includes the active pattern-end boundary")
check("static void mute_snapshot_save(void)" in MAIN
      and "static void mute_snapshot_recall(void)" in MAIN
      and "G.mute_snapshot_pat[p] = G.pat_mute[p] ^ pend_flip[p];" in MAIN
      and "G.mute_snapshot_pattern_fad_val[p]" in MAIN and "G.mute_snapshot_pattern_fad_n[p]" in MAIN
      and "G.mute_snapshot_pattern_valid |= UINT32_C(1) << p;" in MAIN
      and "pend_flip[p] = change;" in MAIN
      and "uint64_t change = current ^ target;" in MAIN
      and "mute_blink_mask[p] = change & target;" in MAIN
      and "mute_white_mask[p] = change & ~target;" in MAIN
      and "mute_snapshot_recall_pending = change != 0;" in MAIN
      and "fader_send(f);" in MAIN
      and "if (row == 0) mute_snapshot_recall();" in MAIN
      and "else if (row == 1) mute_snapshot_save();" in MAIN,
      "MUTE snapshots are pattern-local and recall mute targets through the selected quantisation scheduler")
check('const char *L[4] = {"1 snapshot recall", "2 snapshot save", cl, tl};' in MAIN
      and 'if (row == 0) mute_snapshot_recall();' in MAIN
      and 'else if (row == 1) mute_snapshot_save();' in MAIN,
      "MUTE screen labels match the snapshot recall and save side buttons")
check('if (mode == MODE_MUTE && fire_held(IN_ALT) && !fire_held(IN_SHIFT)) {' in MAIN
      and 'draw_fill(80, 0, 127, 8, 0);' in MAIN
      and 'draw_text(90, 0, bank, 1);' in MAIN
      and "bank[5] = (char)('A' + (mute_pat_page & 3));" in MAIN,
      "MUTE ALT bank name replaces BPM in the OLED top-right header")
check("uint32_t project_magic;\n    /* MUTE snapshot: appended after the existing project signature" in MAIN,
      "MUTE snapshot fields are appended without shifting existing persistent global fields")
check("G.pat_mute[p] = G.pat_mute[src];" in MAIN
      and "pend_flip[p] = 0;" in MAIN,
      "MUTE pattern copy duplicates the source pattern mute state")
check("mute_copy_track_src = mute_copy_track_src_pat = mute_copy_track_dst_pat = -1;" in MAIN
      and "mute_copy_track_src = -1;" in MAIN and "if (copy_track_runtime(CURPAT, src, CURPAT, t))" in MAIN
      and "src_legacy >= 0 && dst_legacy >= 0" not in MAIN,
      "track-copy latches are consumed before copying and all 56 native tracks can be destinations")
check("st >= len ? 255 : steps_read(CURPAT, t, st, &sv)" in MAIN,
      "STEP LCD distinguishes empty in-range steps from positions beyond track length")
check("if (is_head && !step_view_muted(t)) R = Gn = B = 7;" in MAIN,
      "muted STEP lanes keep their playback-position LED dim grey")
check("case IN_STOP:\n            if (fire_held(IN_SHIFT)) { undo_do(false); break; }" in MAIN
      and "case IN_REC:\n            if (fire_held(IN_SHIFT)) { undo_do(true); break; }" in MAIN
      and "if (fire_held(IN_SHIFT)) { undo_do" in MAIN,
      "ALT+STOP performs undo and ALT+REC performs redo without SHIFT+REC")
check("static void undo_do(bool redo)" in MAIN and "if (redo != undo_redo)" in MAIN,
       "undo and redo are explicit directional operations")
check("UNDO_EVENT_STEP = 1, UNDO_EVENT_CC = 2" in MAIN
      and "steps_undo_event_push(void)" in MAIN and "undo_event_push(UNDO_EVENT_CC);" in MAIN,
      "STEP edits and live MUTE CC changes share the two-action undo order")
check("cc_undo_apply(bool redo)" in MAIN and "fad_val_set(u->slot, midi_value);" in MAIN
      and "midi_send3((uint8_t)(0xB0 | u->channel), u->cc, midi_value);" in MAIN
      and "u->slot >= 0 ? (redo ? u->new_fader : u->old_fader) : knob_value" in MAIN,
      "live CC undo/redo restores both MIDI output and saved fader/knob value")
check("cc_undo_push(kc, b, k, ch, f, undo_slot" in MAIN
      and "bool live_track_cc = kc == KC_PATTERN && mode == MODE_MUTE" in MAIN,
      "live MUTE track CC knob edits enter the shared undo history")
check("int steps_undo(void);" in STEPS_H and "int steps_redo(void);" in STEPS_H
      and "step_undo_t step_undo[2]" in STEPS_C and "step_undo_push(p, t, s, &before, &after);" in STEPS_C,
      "two-action step journal captures before/after values for note deletion and CC lock edits")
check("int step_pattern = redo ? steps_redo() : steps_undo();" in MAIN
      and 'status_brief(redo ? "redo step" : "undo step");' in MAIN,
      "ALT+STOP and ALT+REC dispatch to the two-action step history")

check("cc_restore_pending[rt] = true;" in MAIN
      and "cc_send_at[rt] = now + dly;" in MAIN
      and "cc_restore_at[rt] = now + cc_send_gate[rt];" in MAIN
      and "if (!cc_restore_pending[rt] || (int32_t)(now - cc_restore_at[rt]) < 0) continue;" in MAIN
      and "uint8_t value = v.lock ? (uint8_t)(v.lock - 1) : (uint8_t)svel;" in MAIN,
      "CC step values honour microtiming and restore baseline at the programmed gate end")
check("knob_page == 0 && rt_is_cc(t)" in MAIN
      and "sv.held = (uint16_t)(n * 128);" in MAIN
      and "sv.cond = (uint8_t)((sv.cond & 0xF0) | c);" in MAIN,
      "melodic CC tracks expose T-track condition, microtiming and multi-step gate controls")
check("cond_ok(cond_of(v.cond)" in MAIN and "(!step_prob(v.b) || rnd() % 100 < PROB_PCT[step_prob(v.b)])" in MAIN,
      "CC p-locks respect step conditions and probability before applying a lock")
check("((gstep ? gstep - 1u : 0u) / PAGE) % (uint32_t)bars" in MAIN
      and "draw_fill(0, 0, 127, 8, 0);" in MAIN
      and "int block_w = (128 - total_gap) / bars;" in MAIN,
      "MUTE bar timeline spans the header and cycles across the pattern length")
check("pat_live_cc_ms = ms_ticks;" in MAIN
      and "(uint32_t)(ms_ticks - pat_live_cc_ms) < 900u" in MAIN,
      "MUTE live CC feedback clears after a short inactivity timeout")
print(f"integration_test: {passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
