#!/usr/bin/env python3
"""Focused source-wiring regression tests for the current FLAME 56-track fork."""
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
MAIN = (HERE / "main.c").read_text(encoding="utf-8")
MFX_C = (HERE / "sonicell_mfx.c").read_text(encoding="utf-8")
MFX_H = (HERE / "sonicell_mfx.h").read_text(encoding="utf-8")
STEPS_H = (HERE / "steps.h").read_text(encoding="utf-8")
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

# Cross-type copy and cross-pattern gesture.
check("steps_copy_track_between(srcp, src, dstp, dst)" in MAIN and "rt_track_is_melodic(src)" in MAIN,
      "track copy uses the atomic cross-pattern sparse copy helper")
check("drum_note = rt_note(src);" in MAIN and "v.note = drum_note;" in MAIN,
      "T-to-M copy expands the source drum assignment onto each active melodic step")
check("if (steps_read(srcp, src, s, &v) && v.note)" in MAIN and "rt_set_track_note(dst, first_note);" in MAIN,
      "M-to-T copy chooses the first nonzero melodic note as the destination drum assignment")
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
check(not re.search(r"\\broll_[A-Za-z0-9_]*\\b", MAIN)
      and "STEP keeps a fixed knob layout; no bank or page switching." in MAIN,
      "obsolete roller state is absent and STEP keeps its fixed knob layout")
check('static const char *const slot_names[3] = {"MFX1 ", "MFX2 ", "MFX3 "};' in MAIN
      and "sonicell_mfx_name(type)" in MAIN
      and 'draw_text(0, 24, "SELECT: CHANGE EFFECT", 1);' not in MAIN
      and 'draw_text(0, 42, "MFX SLOT 1 / 2 / 3", 1);' not in MAIN
      and '"MFX type "' not in MAIN,
      "DRUM MFX display retains only the selected slot and its current effect name")
check("sonicell_mfx_param_pool" not in MAIN and "sonicell_mfx_label_offset" not in MAIN,
      "MFX parameter-name pool and label decoder are absent from the main UI")
check("-Werror=implicit-function-declaration" in MAKEFILE,
      "firmware build treats undeclared function calls as errors")

# Undo/Redo has been intentionally removed; normal copy and snapshot features remain.
check(not re.search(r"\b(?:undo_do|undo_begin|undo_buf|undo_event_push|cc_undo_push|steps_undo|steps_redo)\b", MAIN)
      and "SHIFT + STOP" not in MAIN and "SHIFT + REC" not in MAIN,
      "Undo/Redo implementation and its hardware shortcuts are absent")
check("static void mute_snapshot_save(void)" in MAIN and "static void mute_snapshot_recall(void)" in MAIN,
      "removing Undo/Redo preserves normal MUTE snapshot save and recall")

# Patch and rhythm-set names use their distinct SonicCell Performance address areas.
PATCH_NAME_C = (HERE / "sonicell_patch_name.c").read_text(encoding="utf-8")
PATCH_NAME_H = (HERE / "sonicell_patch_name.h").read_text(encoding="utf-8")
check("patch_name_request_rhythm" in MAIN
      and "patch_name_request_rhythm)" in MAIN
      and "patch_name_request_rhythm, name" in MAIN,
      "MUTE patch-name requests and response parsing retain the selected Patch/Rhythm type")
check("rhythm ? 0x10u : 0u" in PATCH_NAME_C
      and "message[8] % 0x20u) != expected_offset" in PATCH_NAME_C
      and "SONICELL_PATCH_NAME_LENGTH" in PATCH_NAME_H,
      "rhythm names read twelve bytes from Rhythm Common offset 10 00 while presets use Patch Common offset 00 00")

# MFX selector retains the effect-name list but no parameter metadata dictionaries.
check("sonicell_mfx_names" in MAIN,
      "SonicCell effect-name list remains available to the SELECT effect browser")
name_table = MAIN.split("static const char sonicell_mfx_names[] =", 1)[1].split(
    "static const char *sonicell_mfx_name", 1)[0]
check(r'"THRU\0"' in name_table and r"\\0" not in name_table,
      "SonicCell MFX effect names use real C NUL terminators, not literal backslash-zero text")
check("sonicell_mfx_param_pool" not in MAIN and "sonicell_mfx_label_offset" not in MAIN,
      "obsolete MFX parameter-name and label lookup mappings are absent from the main UI")

# DRUM-mode MFX controls are protected: Part routing, side-button focus and SELECT effect browsing.
check("if (pad >= 0 && mode == MODE_DRUM)" in MAIN
      and "sonicell_part_route_set(G.sonicell_part_route, part, route)" in MAIN
      and "sonicell_part_route_pending_valid[part] = 1u;" in MAIN
      and "sonicell_part_route_queue_all();" in MAIN
      and "sonicell_part_route_pump();" in MAIN
      and "if (n && midi_sendn(message, (int)n))" in MAIN,
      "DRUM pad route changes and startup restore use retryable per-Part SysEx transactions")
check("if (row >= 0 && mode == MODE_DRUM)" in MAIN
      and "sonicell_section_select(&sonicell_selected_section, (unsigned)row)" in MAIN
      and "LED_ROW_G[r]" in MAIN and "LED_ROWSIDE_G[r]" in MAIN,
      "MUTE/SOLO side buttons preserve active MFX destination selection and indicators")
check("else if (mode == MODE_DRUM)" in MAIN
      and "sonicell_effect_type_turn(sonicell_effect_types, section, d" in MAIN
      and "SONICELL_MFX_TYPE_MAX 65u" in MFX_H,
      "SELECT scrolls the independently stored active MFX1/2/3 effect across types 0-65")
check("if (mode == MODE_DRUM)" in MAIN
      and "sonicell_mfx_output_build(sysex, sizeof sysex, 0x10u" in MAIN
      and "SONICELL_MFX_CHORUS_SEND" in MAIN
      and "SONICELL_MFX_REVERB_SEND" in MAIN
      and "SONICELL_MFX_OUTPUT_LEVEL" in MAIN
      and "sonicell_effect_param_receive" not in MAIN,
      "DRUM knob 1-3 control only the three MFX output sends/level; effect-parameter editing and readback remain removed")

check("bool chord_select = mode == MODE_STEP && !step_cc_view && !picker_on()" in MAIN
      and "fire_held(IN_KNOB_SELECT)" in MAIN
      and "fire_held(IN_ROWBTN[r])" in MAIN
      and "step_cc_chord_active = true;" in MAIN
      and "step_cc_view = true;" in MAIN
      and "if (!down || step_cc_chord_active) break;" in MAIN,
      "STEP CC view detects the physical side-button + KNOB SELECT chord and consumes its press event")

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
# SonicCell Performance WRITE USB interruption and reconnect recovery.
disconnect = re.search(
    r"if \(performance_write_active && !tud_midi_mounted\(\)\)\s*\{"
    r"\s*sonicell_performance_write_transfer_cancel\(&performance_write_transfer\);"
    r"\s*performance_write_active = false;"
    r"\s*menu_toast_set\(\"WRITE disconnected\"\);\s*\}",
    MAIN,
)
check(disconnect is not None,
      "USB-MIDI loss cancels the in-flight Performance WRITE before any further transfer polling")
check("if (performance_write_active) {" in MAIN
      and "if (write_n && midi_sendn(performance_write_sysex, (int)write_n))" in MAIN
      and "sonicell_performance_write_transfer_mark_sent(&performance_write_transfer, ms_ticks);" in MAIN,
      "WRITE transfer advances its send timer only after USB-MIDI accepts the packet")
check("sonicell_sources_sent = false;" in MAIN
      and "user_performance_scan_active = false;" in MAIN
      and "user_performance_scan_waiting = false;" in MAIN
      and "Local effect selection is retained; no effect-type readback state." in MAIN,
      "USB-MIDI reconnect resets SonicCell ownership and scans while retaining the local effect selection")


# STEP mode latched per-track CC control.
check("static bool step_cc_view;" in MAIN
      and "step_cc_chord_active" in MAIN
      and "bool chord_select = mode == MODE_STEP && !step_cc_view && !picker_on()" in MAIN
      and "fire_held(IN_KNOB_SELECT)" in MAIN
      and "if (fire_held(IN_ROWBTN[r])) { chord_row = r; break; }" in MAIN
      and "step_cc_view = true;" in MAIN
      and "if (!down || step_cc_chord_active) break;" in MAIN,
      "STEP CC latch is triggered by the debounced physical side-button plus KNOB SELECT chord regardless of event-queue order")
check("mode == MODE_STEP && step_cc_view" in MAIN
      and "mode == MODE_STEP && step_cc_view && armed_track >= 0" in MAIN
      and "pattern_fader_slot((int)ch + 1, f, true, 64)" in MAIN,
      "latched STEP CC view uses the selected track's MIDI channel and existing MUTE fader controls")
check("if (step_cc_view) {" in MAIN
      and 'status_brief("STEP lanes");' in MAIN
      and "step_cc_view = false;" in MAIN
      and "if (mode == MODE_STEP && !picker_on())" in MAIN
      and "case IN_KNOB_SELECT:" in MAIN,
      "second KNOB SELECT press exits latched STEP CC view while the initial latch is not blocked by pick_on")
check("mode == MODE_STEP) { /* STEP has no knob-bank switching" in MAIN
      and "MUTE and latched STEP CC use one fixed bank" in MAIN,
      "STEP knob-bank switching is disabled while retaining the fixed CC control bank")
check("if (row >= 0 && mode == MODE_STEP && step_cc_view)" in MAIN
      and "armed_track = rt;" in MAIN
      and "held_row_turned = true;" in MAIN
      and "else if (held_row == row)" in MAIN,
      "latched STEP CC side buttons retarget the armed track without triggering mute/solo on release")
check(re.search(r'o = cat\(o, " CH"\);\s*o = cat_int\(o, rt_channel\(rt\)\);', MAIN) is not None
      and 'o = cat(o, "  CC "); cat_int(o, bank + 1);' not in MAIN,
      "latched CC OLED heading appends the active MIDI channel without losing the heading buffer")

# MFX output page: effect index/name and three independently addressable controls.
check("*h++ = (char)('0' + type / 10u);" in MAIN
      and "*h++ = (char)('0' + type % 10u);" in MAIN
      and "sonicell_mfx_name(type)" in MAIN,
      "DRUM MFX heading prefixes every effect name with its two-digit 00-65 index")
check('{"DLAY", "REVB", "LEVL"}' in MAIN
      and "sonicell_mfx_chorus_send[section]" in MAIN
      and "sonicell_mfx_reverb_send[section]" in MAIN
      and "sonicell_mfx_output_level[section]" in MAIN
      and "int x = k * 42;" in MAIN
      and "draw_vline(x + 41, 14, 60);" in MAIN
      and "int digits[3] = {values[k] / 100" in MAIN
      and "draw_fill(dx + 1, y" in MAIN,
      "MFX output page matches the three-column MUTE CC OLED layout with labels, large values and separators")
check("sonicell_mfx_output_build" in MAIN
      and "SONICELL_MFX_CHORUS_SEND" in MAIN
      and "SONICELL_MFX_REVERB_SEND" in MAIN
      and "SONICELL_MFX_OUTPUT_LEVEL" in MAIN
      and "midi_sendn(sysex, (int)n)" in MAIN,
      "DRUM knobs 1-3 send live DT1 updates to the currently selected MFX slot")
check("sonicell_mfx_output_build" in MFX_C
      and "{0x10u, 0x00u, 0x02u, 0x00u}" in MFX_C
      and "{0x10u, 0x00u, 0x08u, 0x00u}" in MFX_C
      and "{0x10u, 0x00u, 0x0au, 0x00u}" in MFX_C
      and "address[3] = (uint8_t)(0x01u + (unsigned)param);" in MFX_C,
      "MFX output SysEx uses the manual's separate MFX1/MFX2/MFX3 Performance Common addresses")

# Selector-only MFX intentionally removes all effect-parameter metadata.
# Selector-only MFX workflow: parameter caches, readback, manual recovery,
# bank navigation and Performance-block parameter routing are intentionally absent.
check("sonicell_effect_type_turn(sonicell_effect_types, section, d" in MAIN
      and "sonicell_effect_type_build" in MFX_C
      and "SONICELL_MFX_TYPE_MAX 65u" in MFX_H
      and "sonicell_effect_type_receive" not in MAIN,
      "MFX selector uses the local 0-65 effect list without effect-type readback")
check("sonicell_effect_param_receive" not in MAIN
      and "sonicell_effect_param_request_pump" not in MAIN
      and "sonicell_manual_resync" not in MAIN,
      "selector-only MFX runtime has no parameter readback, polling or manual resync")
check("sonicell_effect_performance_block_parse" not in MAIN
      and "sonicell_effect_param_request_visible_bank" not in MAIN
      and "sonicell_effect_param_request_bank" not in MAIN,
      "selector-only MFX runtime has no parameter cache routing or bank navigation")
check("sonicell_effect_type_turn(sonicell_effect_types, section, d" in MAIN
      and "sonicell_effect_type_build" in MFX_C
      and "SONICELL_MFX_TYPE_MAX 65u" in MFX_H,
      "SELECT advances the local 0-65 effect list and sends the matching DT1 effect-type command")
check("sonicell_effect_type_request_build" not in MFX_C
      and "sonicell_effect_type_response_parse" not in MFX_C
      and "sonicell_effect_type_request" not in MAIN
      and "sonicell_effect_type_receive" not in MAIN
      and 'cat(h, "Reading...")' not in MAIN and 'cat(h, "NO SYSEX")' not in MAIN,
      "MFX selector has no RQ1 readback, response parser, retry scheduler or frozen-reading state")
check("sonicell_effect_types[section] = previous_type;" in MAIN,
      "local MFX effect index rolls back if the USB-MIDI DT1 send fails")

# Simplified MFX workflow: effect selection only; no parameter polling or bank scheduler.
check("sonicell_effect_type_turn(sonicell_effect_types, section, d" in MAIN
      and "sonicell_effect_type_build" in MFX_C
      and "SONICELL_MFX_TYPE_MAX 65u" in MFX_H
      and "sonicell_effect_type_receive" not in MAIN,
      "MFX selector uses the local 0-65 effect list without effect-type readback")
check("sonicell_effect_param_request_pump" not in MAIN,
      "MFX parameter polling pump is removed from the selector-only runtime")
print(f"integration_test: {passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
