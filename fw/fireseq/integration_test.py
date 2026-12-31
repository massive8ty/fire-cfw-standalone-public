#!/usr/bin/env python3
"""Focused source-wiring regression tests for the current FLAME 56-track fork."""
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
MAIN = (HERE / "main.c").read_text(encoding="utf-8")
MFX_C = (HERE / "sonicell_mfx.c").read_text(encoding="utf-8")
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
check(not re.search(r"\broll_[A-Za-z0-9_]*\b", MAIN) and "KNOB: next bank" in MAIN,
      "obsolete roller state and controls are absent")
label_offset_match = re.search(r"static uint16_t sonicell_mfx_label_offset\(uint8_t id\)([\s\S]*?)\n}", MAIN)
check(bool(label_offset_match) and "id*11u" in label_offset_match.group(1)
      and "0x07ffu" in label_offset_match.group(1)
      and "shift>5u" in label_offset_match.group(1)
      and "offset-1u" in label_offset_match.group(1),
      "MFX parameter labels decode the 11-bit packed dictionary and start at the first character")
check("-Werror=implicit-function-declaration" in MAKEFILE,
      "firmware build treats undeclared function calls as errors")

# Undo/Redo has been intentionally removed; normal copy and snapshot features remain.
check(not re.search(r"\b(?:undo_do|undo_begin|undo_buf|undo_event_push|cc_undo_push|steps_undo|steps_redo)\b", MAIN)
      and "SHIFT + STOP" not in MAIN and "SHIFT + REC" not in MAIN,
      "Undo/Redo implementation and its hardware shortcuts are absent")
check("static void mute_snapshot_save(void)" in MAIN and "static void mute_snapshot_recall(void)" in MAIN,
      "removing Undo/Redo preserves normal MUTE snapshot save and recall")

# Exact-string audits for the three retained MFX dictionaries. These tables are already
# deduplicated; keep the invariant so future metadata additions do not silently waste flash.
def string_initializer_entries(source, symbol):
    match = re.search(
        rf"static const char\s+{re.escape(symbol)}\s*\[?[^=;]*=\s*([\s\S]*?);",
        source,
    )
    if not match:
        return None
    return re.findall(r'"((?:\\.|[^"\\])*)"', match.group(1))
names = string_initializer_entries(MAIN, "sonicell_mfx_names")
params = string_initializer_entries(MAIN, "sonicell_mfx_param_pool")
labels = string_initializer_entries((HERE / "sonicell_mfx.c").read_text(encoding="utf-8"), "mfx_label_pool")
check(names is not None and len(names) == len(set(names)),
      "SonicCell MFX effect-name dictionary contains no exact duplicate strings")
check(params is not None and len(params) == len(set(params)),
      "SonicCell MFX parameter-name dictionary contains no exact duplicate strings")
check(labels is not None and len(labels) == len(set(labels)),
      "MFX discrete-value label dictionary contains no exact duplicate strings")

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
      and "sonicell_effect_type_valid[section]=false;" in MAIN
      and "sonicell_effect_param_invalidate(section);" in MAIN,
      "USB-MIDI reconnect resets SonicCell ownership, scan and MFX readback state for a clean session")


# STEP FILTER's final discrete controls must inherit the enum definitions,
# not the packed generic definitions (notably RATE10 for Filter Slope).
check("else if(p==18u){*i=mfx_defs[12];}" in MFX_C
      and "else if(p==19u){*i=mfx_defs[13];}" in MFX_C,
      "STEP FILTER Filter Type and Filter Slope use their exact discrete metadata definitions")

# Roland SonicCell Owner's Manual pp. 199: STEP PAN has 16 steps plus
# Rate, Attack, Input Sync Sw, Input Sync Threshold and Level (21 total).
# SLICER has those controls plus Mode and Shuffle (23 total).
def packed_u_values(source, symbol, width, count):
    match = re.search(rf"static const uint8_t\s+{re.escape(symbol)}\[\d+\]\s*=\s*\{{([\s\S]*?)\}};", source)
    if not match:
        return None
    data = [int(value) for value in re.findall(r"-?\d+", match.group(1))]
    result = []
    for index in range(count):
        bit = index * width
        byte = bit >> 3
        shift = bit & 7
        word = data[byte] | ((data[byte + 1] if byte + 1 < len(data) else 0) << 8)
        result.append((word >> shift) & ((1 << width) - 1))
    return result

mfx_counts = packed_u_values(MFX_C, "mfx_cnt_packed", 5, 21)
mfx_offsets = packed_u_values(MFX_C, "mfx_off_packed", 10, 21)
mfx_ids = packed_u_values(MFX_C, "mfx_ids_packed", 6, 232)
check(mfx_counts is not None and mfx_counts[19] == 21 and mfx_counts[20] == 23,
      "STEP PAN and SLICER expose all manual-documented parameters")
check(mfx_offsets is not None and mfx_ids is not None
      and mfx_offsets[19] + 21 <= len(mfx_ids)
      and mfx_offsets[20] == 209
      and mfx_offsets[20] + 23 <= len(mfx_ids),
      "STEP PAN and SLICER parameter metadata ranges are fully backed by packed IDs")
if mfx_ids is not None and len(mfx_ids) >= 232:
    check(mfx_ids[204:209] == [15, 6, 8, 6, 6],
          "STEP PAN global controls map to Rate, Attack, Input Sync, Threshold and Level metadata")
    check(mfx_ids[225:232] == [15, 6, 8, 6, 48, 6, 6],
          "SLICER global controls map to Rate, Attack, Input Sync, Threshold, Mode, Shuffle and Level metadata")
else:
    check(False, "SLICER packed metadata contains all 23 parameter IDs")
check("MFX_ENUM(DISC_LEGATO_SLASH)" in MFX_C
      and "MFX_ENUM(DISC_LEGATO_SLASH)," in MFX_C,
      "SLICER Mode uses the documented LEGATO/SLASH discrete choices")

# SonicCell parameter DT1 replies must populate the cache consumed by the Flame UI.
receive_start = MAIN.rfind("static bool sonicell_effect_param_receive(const uint8_t *message, size_t length)")
receive_end = MAIN.find("\nstatic uint32_t step_us", receive_start)
receive_body = MAIN[receive_start:receive_end] if receive_start >= 0 and receive_end > receive_start else ""
check("sonicell_effect_param_response_decode" in receive_body
      and "sonicell_effect_params[section][parameter] = semantic_value;" in receive_body
      and "sonicell_effect_param_valid[section][parameter] = true;" in receive_body
      and "sonicell_effect_param_requested[section][parameter] = false;" in receive_body,
      "SonicCell parameter readback stores decoded values and marks them valid for the Flame display")
check("if (sonicell_manual_resync_phase && section == sonicell_manual_resync_section)" in receive_body,
      "manual MFX re-sync ignores stale parameter replies while its full-slot refresh is active")
resync_start = MAIN.rfind("static void sonicell_manual_resync_pump(uint32_t now_ms)")
resync_end = MAIN.find("\nstatic void sonicell_effect_param_request_visible_bank", resync_start)
resync_body = MAIN[resync_start:resync_end] if resync_start >= 0 and resync_end > resync_start else ""
check("if (sonicell_manual_resync_phase && !tud_midi_mounted())" in resync_body
      and "sonicell_manual_resync_phase = 0u;" in resync_body,
      "manual MFX re-sync aborts cleanly when USB-MIDI disconnects")
refresh_start = MAIN.rfind("static void sonicell_effect_param_request_visible_bank(unsigned section)")
refresh_end = MAIN.find("\nstatic void sonicell_effect_param_request_bank", refresh_start)
refresh_body = MAIN[refresh_start:refresh_end] if refresh_start >= 0 and refresh_end > refresh_start else ""
check("for (unsigned p = 0; p < count; ++p)" in refresh_body
      and "sonicell_effect_param_request_one(section, p);" in refresh_body
      and "sonicell_effect_param_valid[section][p] = false;" not in refresh_body,
      "effect loading queues every missing documented parameter without blanking valid cached values")
resync_start = MAIN.rfind("static bool sonicell_manual_resync_start(unsigned section)")
resync_end = MAIN.find("\nstatic void sonicell_manual_resync_pump", resync_start)
resync_start_body = MAIN[resync_start:resync_end] if resync_start >= 0 and resync_end > resync_start else ""
check("sonicell_effect_param_invalidate(section);" in resync_start_body
      and "sonicell_manual_resync_phase = 1u;" in resync_start_body,
      "explicit manual recovery invalidates the selected slot before a complete refresh")


# JOB 871: preserve bank cache and accept complete MFX Performance-block replies.
bank_start = MAIN.rfind("static void sonicell_effect_param_request_bank(unsigned section)")
bank_end = MAIN.find("\nstatic bool sonicell_effect_type_receive", bank_start)
bank_body = MAIN[bank_start:bank_end] if bank_start >= 0 and bank_end > bank_start else ""
check("sonicell_effect_param_request_visible_bank(section);" in bank_body
      and "sonicell_effect_param_valid[section][p] = false;" not in bank_body,
      "bank navigation preserves cached values")
check("sonicell_effect_performance_block_parse(message, length, slot" in MAIN,
      "full Performance-block replies are routed into the MFX cache")
check("bool sonicell_effect_performance_block_parse" in MFX_C
      and "message[11u]!=(uint8_t)effect_type" in MFX_C,
      "Performance-block parser validates slot effect type and parameter metadata")

# JOB 872: all three MFX slots are queued and serviced fairly with bounded retries.
check("for(unsigned p=0;p<count;p++) sonicell_effect_param_request_one(section,p);" in MAIN,
      "acknowledged MFX effect queues its complete documented parameter set")
pump_start = MAIN.find("static void sonicell_effect_param_request_pump(uint32_t now_ms)\\n{")
pump_end = MAIN.find("\\nstatic void sonicell_mfx_output_request_all", pump_start)
pump_body = MAIN[pump_start:pump_end] if pump_start >= 0 and pump_end > pump_start else ""
check("round_robin_section" in pump_body and "(round_robin_section + offset) % 3u" in pump_body,
      "MFX parameter scheduler services all three slots round-robin")
check("sonicell_effect_param_attempts[section][p] >= 8u" in pump_body
      and "sonicell_effect_param_requested[section][p] = false;" in pump_body,
      "unanswered MFX parameter requests stop after a bounded retry count")
check("status_brief(failed ? \"FX partial\" : \"FX synced\")" in pump_body,
      "manual recovery distinguishes complete and partial parameter synchronisation")
print(f"integration_test: {passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
