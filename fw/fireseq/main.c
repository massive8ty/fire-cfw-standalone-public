/* "ORC FW seq" v0.14: the Fire as a standalone step sequencer + live pads, ORC-style controls.
 *
 * 32 tracks x up to 128 steps, each track with its OWN length (polyrhythms), 32 patterns, all saved.
 *   T1-T24 drum tracks (one note each, or a CC: hold row + SHIFT + knob 4); M1-M8 melodic tracks (every step has its own note).
 *   Pads              4 visible tracks x 16 visible steps: tap toggles a step
 *   SHIFT + pad       velocity tier on a lit step: accent (127) -> soft (60) -> normal (100)
 *   ALT + pad         that track's length = up to this step (1-128)
 *   hold pad + knob 1 ratchet 1-4x;  hold pad + knob 2 probability 100/75/50/25 %  (tap a lit pad = off on release)
 *   hold pad + knob 3 the step's note (melodic tracks);  hold pad + knob 4 timing (page 2: gate / TIE / SLIDE)
 *   KNOB MODE button  step knob page 2 (MIXER lit): knob 1 condition, 2 lock value, 3 chord (melodic)
 *   hold row + knob 3 that track's lock CC;  hold PERFORM = FILL (for FILL conditions)
 *   tap PERFORM       FADERS: up to 32 CC faders, 4 rows at a time, each its own CC / channel / colour
 *   v0.40 second views: NOTE again = CHORD mode, DRUM again = MUTE mode, PERFORM again = UNIVERSAL;
 *                     hold NOTE = the key page (scale, root, NOTE layout); SHIFT + a row button = solo (keys.h for the rules)
 *   UNIVERSAL         (v0.31; v0.38 NOTE x2; v0.40 PERFORM x2): 8 pages of pads + knobs stored ON THE FIRE (uni.h), set up from
 *                     the ORC web page (host 10-15) or here. GRID < > page; KNOB MODE = knob bank 1-4; SHIFT held = each
 *                     pad's SHIFT assignment (UNI_LAYER_BTN). Editing (UNI_EDIT_BTN = ALT held):
 *     ALT + tap pad   edit it (it plays, so you hear it); + SHIFT = its SHIFT assignment. Knobs: 1 type, 2 channel,
 *                     3 number, 4 value; KNOB MODE = page 2: 1 off value, 2 colour. Type "off" = clear it.
 *     ALT + hold A, tap B  copy pad A to pad B;   ALT + turn a knob = edit that knob (1 type, 2 ch, 3 CC, 4 start)
 *     let ALT go      done: saved like any edit (3 s later; AUTOSAVE off = on SAVE NOW)
 *   GRID < >          step page (1-16, 17-32 ... 113-128)
 *   SELECT turn       scroll tracks one row        SHIFT + SELECT: tempo (SHIFT+ALT: x10)
 *   SHIFT + PATTERN   scroll tracks a page (4 rows)
 *   hold STEP + SELECT  turn = 4 tracks a click; push = jump T1 <-> M1 (v0.47)
 *   PATTERN up/down   pattern 1-32 (queued to the 16-step bar while playing); ALT + it = duplicate into it
 *   hold PATTERN      the pattern picker: tap one of patterns 1-32 (top two rows); knob 1 = its colour
 *   PLAY / STOP       start-stop / stop + rewind;  SHIFT + PLAY = MIDI clock out on/off;  ALT + STEP (tapped) = tap tempo
 *   PATTERN/SONG      tap = tap tempo (its light = the beat); hold + a pad / knob = what it sends (+ edit the
 *                     mapping); SHIFT + it = that, latched (v0.42; song mode is gone: MUTE mode's chains instead)
 *   Row buttons       tap = mute that track; hold + knob 1 = its channel, hold + knob 2 = its note
 *   Knob 1            swing 50-75 %      Knobs 2-4: relative CC 17-19 on channel 1 (65 = +1, 63 = -1)
 *   STEP / NOTE / DRUM  what the pads do: edit steps / play a keyboard / play the 16 tracks (the sequencer keeps running)
 *   NOTE mode         rows a fourth apart (or the key page's layout), the key lit; GRID < > octave (SHIFT: semitone); SELECT = which melodic
 *                     track it plays (M1-M8, on that track's channel), ALT + SELECT = that channel; REC = record into it
 *   DRUM mode         four 4x4 grids side by side (pad 1 bottom-left), each with its own channel + notes
 *                     (chromatic from a base note); ALT + tap a group, then knobs 1-3 edit it;
 *                     REC = record hits into the pattern (onto the track with that note + channel, else a free track)
 *   Live pads         fixed velocity 100, SHIFT held = accent 127
 *   MIDI in           follows external clock (F8 / FA / FB / FC); F0 47 7F 43 72 00 00 F7 = reboot to DFU
 * Steps are stored sparsely (steps.c: only lit steps take memory, a shared pool for all patterns).
 * Saved to flash sector 5 (store2.c), 3 s after the last edit; only changed patterns are written.
 * Moving around (pattern choice, mutes, octave ...) doesn't start a save; it rides along with the next one.
 * Safety nets: watchdog (~2 s), watchdog reset -> DFU, faults -> DFU.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "stm32f4xx.h"
#include "tusb.h"
#include "draw.h"
#include "oled.h"
#include "fire_hw.h"
#include "store2.h"
#include "store.h"                                  /* legacy (v1/v2) format: migration only */
#include "steps.h"
#include "play.h"
#include "screens.h"
#include "crash.h"
#include "ctl.h"                                    /* the control decisions (tested on the host: ctl_test.c) */
#include "uni.h"                                    /* v0.31 UNIVERSAL mode logic (uni_test.c) */
#include "compact.h"                                /* v0.31 the save area clean-up (compact_test.c) */
#include "keys.h"                                   /* v0.40 key + scale, CHORD + MUTE modes (keys_test.c) */
#include "patch_catalog.h"                          /* CSV-derived category and bank/program ranges */
#include "sonicell_mfx.h"
#include "sonicell_parts.h"                          /* CSV-derived category and bank/program ranges */

/* noinline on the functions main() calls that own buffers or parse input (render, draw_*, host_cmd, midi_*,
   handle_events, paint): main() never returns, so anything inlined into it is never canary-checked
   (-fstack-protector-strong checks at a function's return). Found by the 2026-10-14 crash hunt. */
/* The build id: a hash of the sources (Makefile), so the same sources always give the same image. It goes into a
   crash record, and host_crash.py finds this tag in the ELF to refuse to symbolise against the wrong build. */
#ifndef BUILD_ID
#define BUILD_ID 0u
#define BUILD_ID_STR "00000000"
#endif
__attribute__((used)) static const char BUILD_TAG[] = "ORCBUILD=" BUILD_ID_STR;
/* The release name BROWSER > About shows (v0.35, 2026-11-12: a tester's photo of that page says which build they run).
   Bump it with every release; the build id above changes by itself. */
#define FW_VERSION "v0.49d"
#include <math.h>
#include <stddef.h>

#define DTRACKS 16                                  /* drum tracks T1-T16: one note per track */
#define MTRACKS 8                                   /* melodic tracks M1-M8 (tracks 16-23): a note per step */
#define XTRACKS 8                                   /* v0.29: drum tracks T17-T24 = tracks 24-31 (after the melodic ones, so older saves keep their places) */
#define TRACKS (DTRACKS + MTRACKS + XTRACKS)
#define TRACKS_V28 24                               /* the per-track arrays of the settings record up to v0.28 */

/* Runtime and persistent step storage share one logical order:
   T1-T32 = 0-31, M33-M56 = 32-55. The UI/MIDI engine still has the
   legacy order T1-T16, M1-M8, T17-T24 at its boundary. */
#define RT_DRUM_TRACKS 32
#define RT_MEL_TRACKS 24
#define RT_TRACKS (RT_DRUM_TRACKS + RT_MEL_TRACKS)
static inline int engine_step_track(int t)
{
    /* The engine's legacy order is T1-T16, M1-M8, T17-T24. Reuse the
       tested v3 mapping so M1-M8 land at storage 32-39, not T25-T32. */
    return steps_legacy_track_target(3, t);
}
/* Per-track live state is stored in the same 56-track order as step data.
   The current UI/dispatcher still passes legacy engine indexes; this adapter
   is the only boundary for those state arrays. */
static inline int engine_state_track(int t) { return engine_step_track(t); }
static inline bool engine_steps_read(int p, int t, int s, step_t *v) { return steps_read(p, engine_step_track(t), s, v); }
static inline bool engine_steps_write(int p, int t, int s, const step_t *v) { return steps_write(p, engine_step_track(t), s, v); }
static inline uint8_t engine_steps_get(int p, int t, int s) { return steps_get(p, engine_step_track(t), s); }
static inline uint8_t engine_steps_note(int p, int t, int s) { return steps_note(p, engine_step_track(t), s); }
static inline bool engine_steps_set(int p, int t, int s, uint8_t b, uint8_t n) { return steps_set(p, engine_step_track(t), s, b, n); }
static inline bool engine_steps_set_byte(int p, int t, int s, uint8_t b) { return steps_set_byte(p, engine_step_track(t), s, b); }
static inline bool engine_steps_track_used(int p, int t) { return steps_track_used(p, engine_step_track(t)); }
static inline bool engine_steps_track_empty(int t) { return steps_track_empty(engine_step_track(t)); }
static inline bool engine_steps_rotate_track(int p, int t, int d) { return steps_rotate_track(p, engine_step_track(t), d); }
static inline bool engine_steps_copy_track(int p, int src, int dst) { return steps_copy_track(p, engine_step_track(src), engine_step_track(dst)); }
static inline bool rt_track_is_melodic(int t) { return t >= RT_DRUM_TRACKS && t < RT_TRACKS; }
_Static_assert(RT_TRACKS == ST_TRACKS && RT_DRUM_TRACKS == ST_MEL_FIRST
               && RT_DRUM_TRACKS + RT_MEL_TRACKS == ST_MEL_END,
               "runtime and step storage track counts");
                               /* the per-track arrays of the settings record up to v0.28 */
#define MAXSTEPS 128
#define PATTERNS 16
#define VIEW_ROWS 4
#define PAGE 16
#define PAGES (MAXSTEPS / PAGE)

volatile uint32_t ms_ticks;
void SysTick_Handler(void) { ms_ticks++; }
uint32_t tusb_time_millis_api(void) { return ms_ticks; }
void OTG_FS_IRQHandler(void) { tusb_int_handler(0, true); }

static void bk_enable(void)                         /* the RTC backup registers: they survive a reset */
{
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    PWR->CR |= PWR_CR_DBP;
}

static void __attribute__((noreturn)) reboot_to_dfu(void)
{
    __disable_irq();
    bk_enable();
    RTC->BKP0R = 1u;                                /* the Akai bootloader reads this: 1 = go to DFU (update mode) */
    NVIC_SystemReset();
}

/* Crash recorder (crash.h). Backup registers: 0 = DFU flag, 1 = 0xC0DE0000 | cause (a valid record), 2 = the main-loop
   stage right now, 3-8 = PC, LR, xPSR, CFSR, HFSR, fault address, 9 = uptime ms at the crash, 10 = consecutive early
   crashes, 11 = total, 12 = heartbeat (ms, written every second), 13 = the stage the crash happened in. */
#define BK_MAGIC 0xC0DE0000u
static inline void crash_stage(uint32_t st) { RTC->BKP2R = st; }
static inline bool bk_valid(void) { return (RTC->BKP1R & 0xFFFF0000u) == BK_MAGIC; }

static void crash_record(uint32_t cause, uint32_t pc, uint32_t lr, uint32_t psr, uint32_t cfsr, uint32_t hfsr, uint32_t addr,
                         uint32_t up_ms, uint32_t stage, bool *dfu)
{
    uint32_t prev = bk_valid() ? RTC->BKP10R : 0, total = bk_valid() ? RTC->BKP11R : 0;
    crash_decision_t d = crash_decide(prev, up_ms);
    RTC->BKP3R = pc; RTC->BKP4R = lr; RTC->BKP5R = psr; RTC->BKP6R = cfsr; RTC->BKP7R = hfsr; RTC->BKP8R = addr;
    RTC->BKP9R = up_ms; RTC->BKP10R = d.count; RTC->BKP11R = total + 1; RTC->BKP13R = stage;
    RTC->BKP14R = BUILD_ID;                         /* which image crashed: an address only means something against ITS ELF */
    RTC->BKP1R = BK_MAGIC | cause;
    *dfu = d.dfu != 0;
}

/* Stack high-water mark: at boot the free RAM between the end of .bss and the stack is filled with a pattern; the
   lowest word that no longer holds it is the deepest the stack has reached (RAM survives a reset, so a watchdog
   restart can still read the previous run's mark before painting again). BKP15 = SP at a fault, 16 = the low point. */
extern uint32_t _enoinit, _estack;                  /* the stack's free space runs from _enoinit (after .bss + .noinit) */
#define STACK_PAINT 0xA5C3A5C3u
static void stack_paint(void)
{
    uint32_t *p = &_enoinit, *lim = (uint32_t *)(__get_MSP() - 256);
    while (p < lim) *p++ = STACK_PAINT;
}
static uint32_t stack_low(void)                     /* address of the deepest stack word ever written (the top = none) */
{
    const uint32_t *p = &_enoinit;
    while (p < &_estack && *p == STACK_PAINT) p++;
    return (uint32_t)p;
}

/* The stack around the last fault, kept across the reset (.noinit: not zeroed, not painted): the exception frame and
   above it the interrupted code's saved registers and return addresses = a call chain (host command 08). */
#define SNAP_MAGIC 0x5AC4F00Du
static struct { uint32_t magic, base, w[CRASH_STACK_WORDS]; } crash_snap __attribute__((section(".noinit")));
static void snap_take(const uint32_t *from)
{
    crash_snap.magic = 0;
    const uint32_t *top = &_estack;
    if (from < (const uint32_t *)0x20000000u || from >= top) return;   /* not a RAM stack address: nothing to keep */
    for (int i = 0; i < CRASH_STACK_WORDS; i++) crash_snap.w[i] = from + i < top ? from[i] : 0;
    crash_snap.base = (uint32_t)from;
    crash_snap.magic = SNAP_MAGIC;
}

/* SRAM is never code here (.data is data only), so the MPU marks it execute-never: a jump into RAM (a smashed return
   address or function pointer, the 2026-10-13 22:09 crash) faults on its FIRST instruction as a MemManage fault with
   PC = that RAM address, while LR still names the call / return that went wrong. Everything else keeps the default
   map (PRIVDEFENA); the firmware runs privileged throughout. */
static void mpu_ram_xn(void)
{
    MPU->CTRL = 0;
    MPU->RNR = 0;
    MPU->RBAR = 0x20000000u;
    MPU->RASR = MPU_RASR_XN_Msk | (3u << MPU_RASR_AP_Pos) | (1u << MPU_RASR_TEX_Pos) | MPU_RASR_C_Msk | MPU_RASR_B_Msk
              | (15u << MPU_RASR_SIZE_Pos) | MPU_RASR_ENABLE_Msk;   /* 64 KB (2^(15+1)), full access, normal WBWA, XN */
    MPU->CTRL = MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_ENABLE_Msk;
    SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk;
    __DSB(); __ISB();
}

/* A fault: record it and restart the app (a crash LOOP, 3 early crashes in a row, still goes to DFU). */
void __attribute__((noreturn, used)) crash_from_fault(const uint32_t *f, uint32_t cause)
{
    __disable_irq();
    bk_enable();
    uint32_t cfsr = SCB->CFSR;
    uint32_t addr = (cfsr & (1u << 15)) ? SCB->BFAR : (cfsr & (1u << 7)) ? SCB->MMFAR : 0;   /* BFARVALID / MMARVALID */
    if (cause == CRASH_WATCH) { addr = DWT->COMP0; DWT->FUNCTION0 = 0; }   /* the watched word that was written */
    bool dfu;
    crash_record(cause, f ? f[6] : 0, f ? f[5] : 0, f ? f[7] : 0, cfsr, SCB->HFSR, addr, ms_ticks, RTC->BKP2R, &dfu);
    RTC->BKP15R = (uint32_t)f; RTC->BKP16R = stack_low();
    snap_take(f);
    RTC->BKP0R = dfu ? 1u : 0u;
    NVIC_SystemReset();
}

/* -fstack-protector-strong: every function with a local array checks a guard word on return. A buffer that overran
   lands here (cause "stack smash") with PC = the function whose buffer it was, instead of returning into garbage
   (the 2026-10-13 22:09 crash: HardFault, invalid state, PC 0x30, LR in the stack = a smashed return address). */
__attribute__((used)) uint32_t __stack_chk_guard = 0xE2B7C94Du;   /* (used: -flto would drop it, v0.40e) */
void __attribute__((noreturn, used)) __stack_chk_fail(void)
{
    uint32_t ra = (uint32_t)__builtin_return_address(0);
    __disable_irq();
    bk_enable();
    bool dfu;
    crash_record(CRASH_STACK, ra, ra, __get_xPSR(), 0, 0, 0, ms_ticks, RTC->BKP2R, &dfu);
    RTC->BKP15R = __get_MSP(); RTC->BKP16R = stack_low();
    snap_take((const uint32_t *)__get_MSP());
    RTC->BKP0R = dfu ? 1u : 0u;
    NVIC_SystemReset();
}

/* v0.29d diagnostic: TIM4's own stack check failed (fire_hw.c, kinds in fire_hw.h). Recorded like a fault, but with
   the fields reused: PC / LR / xPSR = the INTERRUPTED code's (from the frame at TIM4's entry SP), CFSR = the kind,
   HFSR = TIM4's SP as it started, addr = TIM4's entry SP, SP = TIM4's SP now. The snapshot starts at the lower of the
   two SPs, so it holds TIM4's own frame and the interrupted code's frame above it. */
void __attribute__((noreturn, used)) tim4_slip(uint32_t kind, uint32_t sp_in, uint32_t sp0, uint32_t sp_now)
{
    __disable_irq();
    bk_enable();
    const volatile uint32_t *f = (const volatile uint32_t *)sp_in;
    bool dfu;
    crash_record(CRASH_SLIP, f[6], f[5], f[7], kind, sp0, sp_in, ms_ticks, RTC->BKP2R, &dfu);
    RTC->BKP15R = sp_now; RTC->BKP16R = stack_low();
    snap_take((const uint32_t *)(sp_now < sp0 ? sp_now : sp0));
    RTC->BKP0R = dfu ? 1u : 0u;
    NVIC_SystemReset();
}

/* The handlers read which stack the fault came from, hand its frame (R0-R3, R12, LR, PC, xPSR) to crash_from_fault. */
#define CRASH_VECTOR(name, cause) \
    void __attribute__((naked)) name(void) \
    { __asm volatile("tst lr, #4\n\tite eq\n\tmrseq r0, msp\n\tmrsne r0, psp\n\tmovs r1, #" #cause "\n\tb crash_from_fault\n\t"); }
CRASH_VECTOR(HardFault_Handler, 1)                  /* CRASH_HARD */
CRASH_VECTOR(MemManage_Handler, 2)                  /* CRASH_MEM */
CRASH_VECTOR(BusFault_Handler, 3)                   /* CRASH_BUS */
CRASH_VECTOR(UsageFault_Handler, 4)                 /* CRASH_USAGE */
CRASH_VECTOR(DebugMon_Handler, 7)                   /* CRASH_WATCH: the DWT canary watchpoint (fire_hw.c TIM4) fired: stacked PC =
                                                       just after the writing instruction, xPSR = the context that wrote */

/* The debug monitor (no debugger needed): DWT watchpoints raise DebugMon. Priority 0, so it preempts TIM4 itself. */
static void dbgmon_init(void)
{
    DWT->FUNCTION0 = 0;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk | CoreDebug_DEMCR_MON_EN_Msk;
    NVIC_SetPriority(DebugMonitor_IRQn, 0);
}

static void clock_init(void)
{
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY)) {}
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR = (PWR->CR & ~PWR_CR_VOS) | PWR_CR_VOS_1;
    /* v0.33b: 3 wait states (was 2). 2 is only in spec at 84 MHz while VDD stays above 2.7 V, with no margin, and the
       2026-11-11 crashes were an instruction fetched with one bit wrong (crash.h T4V_ENTRY). More is always legal. */
    FLASH->ACR = FLASH_ACR_LATENCY_3WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    RCC->PLLCFGR = 0x07415408u;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {}
    RCC->CFGR = RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}
    SystemCoreClock = 84000000u;
}

static void usb_pins_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;
    GPIOA->MODER   = (GPIOA->MODER & ~(0xFu << 22)) | (0xAu << 22);
    GPIOA->OSPEEDR |= 0xFu << 22;
    GPIOA->AFR[1]  = (GPIOA->AFR[1] & ~(0xFFu << 12)) | (0xAAu << 12);
    RCC->AHB2ENR |= RCC_AHB2ENR_OTGFSEN;
    (void)RCC->AHB2ENR;
}

/* 1 MHz free-running microsecond clock (TIM2, 32-bit) */
static void us_clock_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;
    TIM2->PSC = 83;
    TIM2->ARR = 0xFFFFFFFFu;
    TIM2->EGR = 1;
    TIM2->CR1 = TIM_CR1_CEN;
}
static inline uint32_t us_now(void) { return TIM2->CNT; }

/* ---------- tracks, patterns, settings ---------- */

static const uint8_t DEF_NOTE[DTRACKS] = {36, 38, 42, 46, 39, 37, 41, 45, 48, 49, 51, 56, 54, 70, 75, 63};
static const uint8_t XDEF_NOTE[XTRACKS] = {60, 61, 62, 64, 65, 66, 67, 68};   /* T17-T24 (none of T1-T16's) */
enum { LV_OFF, LV_SOFT, LV_NORMAL, LV_ACCENT };
static const uint8_t LEVEL_VEL[4] = {0, 60, 100, 127};
static const uint8_t LEVEL_BRIGHT[4] = {0, 2, 4, 7};

/* Saved global record. Fields are only ever appended; zero = default.
   (Patterns: steps.c. Old full-size pattern records, v0.4-v0.9, are converted at boot: load_state.) */
typedef struct {
    uint16_t bpm;
    uint8_t cur_pat, swing, clock_out, reserved0;
    uint16_t mute_bits;                             /* T1-T16 */
    uint8_t note[DTRACKS];                          /* 0 = default */
    uint8_t chan[DTRACKS];                          /* 1-16, 0 = 10 */
    uint8_t lock_cc[TRACKS_V28];                    /* v0.11 (was reserved, always 0): the CC a track's step locks send, 0 = none (T17-T24: x_lock_cc) */
    /* Retired Song-mode fields: retained in place for on-flash settings compatibility. */
    uint8_t reserved_song_legacy[33];
    /* v0.8: live keyboard (taken from the reserved bytes: older saves read zero = defaults) */
    uint8_t kb_track;                               /* NOTE mode plays melodic track M(1 + this), 0-7 */
    uint8_t kb_base;                                /* NOTE mode bottom-left note, 0 = 48 (C3) */
    /* v0.9: melodic tracks */
    uint8_t m_chan[MTRACKS];                        /* 1-16, 0 = default (M1 = 1 ... M8 = 8) */
    uint8_t m_mute;                                 /* bit i = M(i+1) muted */
    uint8_t reserved2[7];
    /* v0.13: faders (appended: an older save reads fad_init 0 -> the default 16 are set up) */
    uint8_t fad_init;                               /* 1 = the list below has been set up */
    uint8_t fad_n;                                  /* how many faders, 0-32 */
    uint8_t fad_cc[32], fad_ch[32], fad_col[32], fad_val[32];   /* legacy slots 0-31; keep offsets stable */
    /* v0.15: lights + menu (taken from the reserved bytes: an older save reads lt_init 0 -> defaults) */
    uint8_t lt_init;                                /* 1 = the lights settings below have been set up */
    uint8_t lt_mode;                                /* (unused since v0.31r: the shows are gone; kept so the save layout never moves) */
    uint8_t lt_speed;                               /* (unused since v0.31r, ditto) */
    uint8_t lt_idle;                                /* (unused since v0.31r: nothing starts by itself) */
    uint8_t lt_smooth;                              /* 1 = temporal dithering between pad levels */
    uint8_t autosave_off;                           /* 1 = nothing saves until SAVE NOW (menu) */
    uint8_t lt_bars;                                /* VU bar look: 0 snappy, 1 smooth, 2 whole, 3 heat, 4 heat smooth (0 = what an older save reads) */
    uint8_t lt_flip;                                /* 1 = the heat looks are flipped: cool base, hot tip (0 = what an older save reads) */
    uint8_t lt_idle_v18;                            /* v0.18: 1 = Idle start was switched OFF once (the owner never wanted the screen saver) */
    uint8_t pad_hold;                               /* v0.28: index into PAD_HOLD_MS, how long a live pad must stay up before its release counts */
    uint8_t pad_hold_v28;                           /* v0.28: 1 = pad_hold has been set up (an older save reads 0 -> the default) */
    uint8_t reserved_daw_proto;                     /* reserved: preserve saved-settings byte layout */
    uint8_t reserved_start_as;                      /* retired FL Studio selector; retained for save-layout compatibility */
    uint8_t reserved3[1];
    /* v0.14: 32 patterns, each with a colour (appended) */
    uint8_t pat_col[32];                            /* colour 0-15 + 1, 0 = default (pattern number mod 16) */
    /* v0.20 (appended: an older save reads zeros = exactly the old behaviour) */
    uint8_t knob_bank;                              /* free knobs: bank 0-3 (KNOB MODE with nothing held; the 4 lights show it) */
    uint8_t kb_fn[4][4];                            /* [bank][knob]: 0 = default, 1-127 = CC n, KB_SWING, KB_TEMPO */
    uint8_t kb_ch[4][4];                            /* 0 = channel 1, 1-16 */
    uint8_t kb_abs[4][4];                           /* 0 = relative (64 +- steps), 1 = absolute (a value 0-127 the knob moves) */
    uint8_t mark_off;                               /* 1 = no beat / bar marks on the step grid */
    uint8_t mark_col;                               /* index into MARK_RGB (0 = dim blue) */
    uint8_t mark_space;                             /* 0 = every beat, 1 = every bar, 2 = both (the bar one brighter) */
    /* v0.23 (appended: an older save reads zeros = every track at full volume, exactly the old behaviour) */
    uint8_t trk_lvl[TRACKS_V28];                    /* per-track volume (the STEP faders): 0 = full, else level 0-126 + 1 (ctl_trk_level) */
    /* v0.29: tracks T17-T24 (tracks 24-31) + CC tracks (appended: an older save reads zeros = defaults, every track plays notes) */
    uint8_t x_note[XTRACKS];                        /* T17-T24's note (a CC track: its CC number), 0 = default */
    uint8_t x_chan[XTRACKS];                        /* 1-16, 0 = 10 */
    uint8_t x_mute;                                 /* bit i = T(17+i) muted */
    uint8_t x_lock_cc[XTRACKS];                     /* as lock_cc */
    uint8_t x_trk_lvl[XTRACKS];                     /* as trk_lvl */
    uint8_t cc_trk[4];                              /* bit t (any drum track 0-31) = the track sends a CC (its note = the CC number), not a note */
    uint8_t rec_loose;                              /* v0.49 REC quantize (BROWSER, first row): 0 = on (a note lands on its step), 1 = off
                                                       (as played); was reserved4[1] (an older save reads 0 = on, as before) */
    /* v0.29: the free-knob banks PER SECTION (appended): [0] NOTE mode, [1] DRUM mode, [2] the MPC remote; STEP mode keeps
       knob_bank / kb_fn / kb_ch / kb_abs above. kbx_init 0 (an older save) = each starts as a copy of the STEP banks. */
    uint8_t kbx_bank[3];
    uint8_t kbx_fn[3][4][4], kbx_ch[3][4][4], kbx_abs[3][4][4];
    uint8_t kbx_init;
    /* v0.31 (appended: an older save reads zeros = page 1, bank 1): UNIVERSAL mode's page (0-7) and knob bank (0-3) */
    uint8_t uni_page, uni_bank;
    /* v0.40 (appended: an older save reads zeros = C major, chromatic keyboard, the default chord rows, empty chord slots,
       no mute groups, mutes at once) */
    uint8_t key_root;                               /* 0-11 = C .. B (hold NOTE) */
    uint8_t key_scale;                              /* KEY_NAME index + 1, 0 = KEY_DEFAULT_SCALE (Major) */
    uint8_t note_layout;                            /* v0.40d-v0.43 NOTE layout choice; v0.44 unused (NOTE = the bass layout, fixed) */
    uint8_t mute_timing;                            /* MUTE mode: MT_NOW / MT_BEAT / MT_BAR */
    uint8_t crow_trk[4];                            /* CHORD's keyboards (v0.45: [0], [1]): 0 = default (v0.46: the next track(s) after NOTE's), 1-8 = M1-M8 */
    uint8_t crow_oct[4];                            /* their octave + 1 (the row's C = 12 x (octave + 1)), 0 = default */
    uint8_t cslot[CH_SLOTS][3];                     /* the chord row's 8 user slots (keys.h cslot_*) */
    uint8_t mgrp[28];                               /* STACK-only membership, 4 bits per track (keys.h stack56_*) */
    uint8_t pad_vel;                                /* v0.42 live pads' velocity 1-127, 0 = 100 (BROWSER > Playing, a knob bank) */
    uint8_t cslot4[CH_SLOTS];                       /* v0.43 each chord slot's 4th note (the slot's cslot[] + this = keys.h's 4 bytes) */
    uint8_t ch_oct;                                 /* v0.44 CHORD: the chord pads' octave offset + 8 (0 = none) */
    uint8_t ch_inv;                                 /* v0.44 CHORD: their inversion 0-3 */
    uint8_t root_hi;                                /* v0.44 CHORD: the root came from the piano's high C (chord pads an octave up) */
    /* Retired Song-mode extension: keep its 225 bytes reserved to preserve later field offsets. */
    uint8_t reserved_song_extension[225];
    uint8_t bank_view[4];                           /* v0.47 each STEP knob bank's first track on screen + 1 (0 = T1 / T5 / M1 / M5) */
    uint8_t pat_knob_banks;                       /* PATTERN/SONG free-knob banks in use, 1-4 (default 2) */
    uint8_t pat_knob_init;                        /* Pattern defaults installed once */
    uint8_t fader_cc7_cleaned;                    /* legacy CC7 faders removed once; later Pattern CC7 entries are retained */
    uint8_t midi_in_ch;                             /* v0.50: MIDI input filter channel, 0 = default channel 16 */
    uint64_t pat_mute[32];                           /* v0.51: each pattern's 32 track mute states */
    uint8_t pat_mute_init;                           /* v0.51: migrate the former global mute state once */
    /* v0.52+ 56-track settings extension. Append only: all pre-existing fields
       retain their on-flash offsets. Existing arrays above remain authoritative
       for T1-T24 and M33-M40; these arrays cover only newly introduced tracks. */
    uint8_t rt_t_note[8];                            /* T25-T32: drum note / CC number, 0 = default */
    uint8_t rt_t_chan[8];                            /* T25-T32: MIDI channel, 0 = channel 10 */
    uint8_t rt_t_lock_cc[8];                         /* T25-T32: step-lock CC, 0 = none */
    uint8_t rt_t_lvl[8];                             /* T25-T32: track level, 0 = full */
    uint8_t rt_m_chan[16];                           /* M41-M56: MIDI channel, 0 = track default */
    uint8_t rt_m_lock_cc[16];                        /* M41-M56: step-lock CC, 0 = none */
    uint8_t rt_m_lvl[16];
    uint32_t project_magic;
    /* MUTE snapshot: appended after the existing project signature to preserve prior field offsets. */
    /* Keep the original snapshot fields byte-for-byte for older global records. */
    uint8_t mute_snapshot_valid;                    /* legacy global-snapshot flag; no longer used */
    uint64_t mute_snapshot_pat[32];                 /* now stores the mute mask for each pattern */
    uint8_t mute_snapshot_fad_n;                    /* legacy field; no longer used */
    uint8_t mute_snapshot_fad_val[32];              /* legacy field; no longer used */
    /* New per-pattern snapshot data, appended to preserve every earlier flash offset. */
    uint32_t mute_snapshot_pattern_valid;           /* bit p: pattern p has a saved snapshot */
    uint8_t mute_snapshot_pattern_fad_n[32];        /* configured CC FADERS count at capture */
    uint8_t mute_snapshot_pattern_fad_val[32][32];  /* legacy snapshot values 0-31 */
    /* v0.57: append-only CC fader expansion. These fields must remain after every v0.56 field. */
    uint8_t fad_cc_ext[80], fad_ch_ext[80], fad_col_ext[80], fad_val_ext[80];
    uint8_t mute_snapshot_pattern_fad_val_ext[PATTERNS][80];
    /* v0.58: M33-M56 can also be CC tracks; zero CC number means default CC 1. */
    uint8_t rt_m_cc_flags[3];
    uint8_t rt_m_cc_num[RT_MEL_TRACKS];
    /* v0.59: persistent favourites, one bit for each of the 1,274 CSV category/index entries. */
    uint8_t patch_favourites[(PATCH_TOTAL + 7) / 8];
    /* v0.60: one persistent MFX/L-R allocation per SonicCell Performance Part. */
    uint8_t sonicell_part_route[SONICELL_PART_COUNT];
} global_t;

/* The sequencer engine still exposes its legacy 32-track layout; steps.c now reserves
   the expanded 56-track storage layout. Do not assert that their track indexes match:
   legacy engine indexes 16-23 are melodic, while storage indexes 32-55 are melodic. */
_Static_assert(TRACKS <= ST_TRACKS && TRACKS_V28 == ST_TRACKS_V2
               && PATTERNS == ST_PATTERNS && MAXSTEPS == ST_MAXSTEPS, "steps.h sizes");
_Static_assert(ST_REC_HDR + ST_POOL <= S2_MAX_RECORD, "a pattern must fit one save record");
_Static_assert(offsetof(global_t, pat_mute_init) > offsetof(global_t, midi_in_ch), "pat_mute_init must remain after the previous global settings");
static global_t G;
/* Logical 0..111 accessors keep the original 32-slot flash layout intact. */
static inline uint8_t fad_cc_get(int i) { return i < 32 ? G.fad_cc[i] : G.fad_cc_ext[i - 32]; }
static inline uint8_t fad_ch_get(int i) { return i < 32 ? G.fad_ch[i] : G.fad_ch_ext[i - 32]; }
static inline uint8_t fad_col_get(int i) { return i < 32 ? G.fad_col[i] : G.fad_col_ext[i - 32]; }
static inline uint8_t fad_val_get(int i) { return i < 32 ? G.fad_val[i] : G.fad_val_ext[i - 32]; }
static inline void fad_cc_set(int i, uint8_t v) { if (i < 32) G.fad_cc[i] = v; else G.fad_cc_ext[i - 32] = v; }
static inline void fad_ch_set(int i, uint8_t v) { if (i < 32) G.fad_ch[i] = v; else G.fad_ch_ext[i - 32] = v; }
static inline void fad_col_set(int i, uint8_t v) { if (i < 32) G.fad_col[i] = v; else G.fad_col_ext[i - 32] = v; }
static inline void fad_val_set(int i, uint8_t v) { if (i < 32) G.fad_val[i] = v; else G.fad_val_ext[i - 32] = v; }
/* v0.39s: a checksum of what the newest global record holds (skip identical saves); was a 568-byte copy of it. FNV-1a
   over every byte (padding included, as memcmp compared): a change it misses is a 1 in 4 billion chance, and costs
   only that one settings save being skipped until the next change. */
static uint32_t G_saved_sum;
static uint32_t g_sum(const global_t *g)
{
    const uint8_t *b = (const uint8_t *)g;
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < sizeof *g; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}
static global_t G_snap;                             /* the settings record being written: a copy, so edits never tear it */
static uint32_t saving_size;                        /* pool bytes of the pattern being written (-> steps_saved when done) */
static uint32_t pat_stuck;                          /* bit p: pattern p's saved record didn't fit at boot: never overwrite it */
#define KIND_PAT(p) (17 + (p))                      /* pattern records (steps.c v2, self-describing) */
#define KIND_UNI(p) (49 + (p))                      /* v0.31: UNIVERSAL pages 0-7 (uni.h), kinds 49-56 */
#define IS_KIND_PAT(k) ((k) >= KIND_PAT(0) && (k) < KIND_PAT(PATTERNS))
#define IS_KIND_UNI(k) ((k) >= KIND_UNI(0) && (k) < KIND_UNI(UNI_PAGES))
_Static_assert(KIND_UNI(UNI_PAGES) <= S2_KINDS && KIND_UNI(0) >= KIND_PAT(PATTERNS), "store2 kinds");
#define KIND_CRASH 61                               /* v0.39: the last crash, kept in flash through a power-off */
static bool uni_dirty(void);                        /* (UNIVERSAL section, below) */
#define KIND_PAT_V1(p) (9 + (p))                    /* v0.10's sparse records; kinds 1-8 = the old full-size ones */
static uint32_t pat_dirty;                          /* bit p = pattern p needs saving */
static bool global_dirty;

#define BPM     G.bpm
#define CURPAT  G.cur_pat
static inline bool is_mel(int t) { return t >= DTRACKS && t < DTRACKS + MTRACKS; }
/* Current-note state is indexed by the new melodic storage order, not the legacy engine slot. */
static inline int mel_cur_index(int t) { return engine_step_track(t) - RT_DRUM_TRACKS; }
static inline bool is_x(int t) { return t >= DTRACKS + MTRACKS; }   /* T17-T24 */
static inline int x_of(int t) { return t - DTRACKS - MTRACKS; }
/* CC tracks use the legacy bitmap for T1-T32 and an appended bitmap for M33-M56. */
static inline bool rt_is_cc(int rt)
{
    if (rt >= 0 && rt < RT_DRUM_TRACKS) return ((G.cc_trk[rt >> 3] >> (rt & 7)) & 1u) != 0;
    if (rt >= RT_DRUM_TRACKS && rt < RT_TRACKS) { int m = rt - RT_DRUM_TRACKS; return ((G.rt_m_cc_flags[m >> 3] >> (m & 7)) & 1u) != 0; }
    return false;
}
static inline bool is_cc(int t) { return rt_is_cc(engine_step_track(t)); }
static inline uint8_t rt_note(int rt);
static inline uint8_t rt_cc_number(int rt)
{
    if (rt >= RT_DRUM_TRACKS && rt < RT_TRACKS) { uint8_t n = G.rt_m_cc_num[rt - RT_DRUM_TRACKS]; return n ? n : 1; }
    return rt_note(rt);
}
static inline void rt_set_cc_type(int rt, bool enabled)
{
    if (rt >= 0 && rt < RT_DRUM_TRACKS) {
        uint8_t mask = (uint8_t)(1u << (rt & 7));
        if (enabled) G.cc_trk[rt >> 3] |= mask; else G.cc_trk[rt >> 3] &= (uint8_t)~mask;
    } else if (rt >= RT_DRUM_TRACKS && rt < RT_TRACKS) {
        int m = rt - RT_DRUM_TRACKS; uint8_t mask = (uint8_t)(1u << (m & 7));
        if (enabled) { G.rt_m_cc_flags[m >> 3] |= mask; if (!G.rt_m_cc_num[m]) G.rt_m_cc_num[m] = 1; }
        else G.rt_m_cc_flags[m >> 3] &= (uint8_t)~mask;
    }
}
static inline int rt_tlen(int p, int rt) { int l = (rt >= 0 && rt < RT_TRACKS) ? steps_len[p][rt] : 0; return l ? l : 16; }
/* Settings accessors are defined below; declare their exact types before the
   storage-native playback helpers use them (avoid implicit-int C declarations). */
static inline uint8_t rt_track_note(int t);
static inline uint8_t rt_track_channel(int t);
static inline uint8_t *rt_track_level_p(int t);
/* Legacy engine callers still use the old track order at their boundary. */
static inline int tlen(int p, int t) { return rt_tlen(p, engine_step_track(t)); }
static inline uint8_t rt_note(int rt)
{
    uint8_t n = rt_track_note(rt);
    if (n) return n;
    if (rt < DTRACKS) return DEF_NOTE[rt];
    if (rt < DTRACKS + XTRACKS) return XDEF_NOTE[rt - DTRACKS];
    if (rt < RT_DRUM_TRACKS) return (uint8_t)(72 + rt - DTRACKS - XTRACKS);
    return 0;
}
static inline uint8_t rt_channel(int rt)
{
    uint8_t c = rt_track_channel(rt);
    return c >= 1 && c <= 16 ? c : (rt_track_is_melodic(rt) ? (uint8_t)(rt - RT_DRUM_TRACKS + 1) : 10);
}
static inline int rt_track_level(int rt) { return ctl_trk_level(*rt_track_level_p(rt)); }
static inline int level(int p, int t, int s) { return engine_steps_get(p, t, s) & 3; }
/* Forward declarations for the remaining 56-track settings accessors. */
static inline void rt_set_track_note(int t, uint8_t n);
static inline void rt_set_track_channel(int t, uint8_t ch);
static inline uint8_t *rt_track_lock_cc_p(int t);

static inline uint8_t tnote(int t)                  /* drum tracks only; t is a legacy engine index */
{
    int rt = engine_step_track(t);
    uint8_t n = rt_track_note(rt);
    if (n) return n;
    if (rt < DTRACKS) return DEF_NOTE[rt];
    if (rt < DTRACKS + XTRACKS) return XDEF_NOTE[rt - DTRACKS];
    return (uint8_t)(72 + rt - DTRACKS - XTRACKS); /* T25-T32 defaults */
}
static inline void set_tnote(int t, uint8_t n) { rt_set_track_note(engine_step_track(t), n); }
static inline uint8_t tchan(int t)
{
    int rt = engine_step_track(t);
    uint8_t c = rt_track_channel(rt);
    if (c >= 1 && c <= 16) return c;
    return rt_track_is_melodic(rt) ? (uint8_t)(rt - RT_DRUM_TRACKS + 1) : 10;
}
static inline void set_tchan(int t, uint8_t c) { rt_set_track_channel(engine_step_track(t), c); }
static inline uint8_t *lock_cc_p(int t) { return rt_track_lock_cc_p(engine_step_track(t)); }
static inline uint8_t *trk_lvl_p(int t) { return rt_track_level_p(engine_step_track(t)); }

/* 56-track settings accessors. These use NEW logical indexes (T1-T32 = 0-31,
   M33-M56 = 32-55); legacy engine accessors above remain unchanged until the
   playback/UI migration is performed. */
static inline uint8_t rt_track_note(int t)
{
    if (t < 0 || t >= RT_DRUM_TRACKS) return 0;
    if (t < DTRACKS) return G.note[t];
    if (t < DTRACKS + XTRACKS) return G.x_note[t - DTRACKS];
    return G.rt_t_note[t - DTRACKS - XTRACKS];
}
static inline void rt_set_track_note(int t, uint8_t n)
{
    if (t < 0 || t >= RT_DRUM_TRACKS) return;
    if (t < DTRACKS) G.note[t] = n;
    else if (t < DTRACKS + XTRACKS) G.x_note[t - DTRACKS] = n;
    else G.rt_t_note[t - DTRACKS - XTRACKS] = n;
}

static void edited_global(void);

/* Copy step data across track types and translate the track-level note where needed.
   T -> M expands the drum's configured note onto every active melodic step.
   M -> T takes the first active melodic note as the destination drum's fixed note. */
static bool copy_track_runtime(int srcp, int src, int dstp, int dst)
{
    bool src_mel = rt_track_is_melodic(src), dst_mel = rt_track_is_melodic(dst);
    uint8_t drum_note = 0, first_note = 0;
    if (!src_mel && dst_mel) drum_note = rt_note(src);
    if (src_mel && !dst_mel) {
        for (int s = 0; s < ST_MAXSTEPS; s++) {
            step_t v;
            if (steps_read(srcp, src, s, &v) && v.note) { first_note = v.note; break; }
        }
    }
    if (!steps_copy_track_between(srcp, src, dstp, dst)) return false;
    if (!src_mel && dst_mel) {
        for (int s = 0; s < ST_MAXSTEPS; s++) {
            step_t v;
            if (steps_read(dstp, dst, s, &v)) {
                v.note = drum_note;
                if (!steps_write(dstp, dst, s, &v)) return false;
            }
        }
    } else if (src_mel && !dst_mel && first_note) {
        rt_set_track_note(dst, first_note);
        edited_global();
    }
    return true;
}
static inline uint8_t rt_track_channel(int t)
{
    if (t < 0 || t >= RT_TRACKS) return 0;
    if (t < DTRACKS) return G.chan[t];
    if (t < DTRACKS + XTRACKS) return G.x_chan[t - DTRACKS];
    if (t < RT_DRUM_TRACKS) return G.rt_t_chan[t - DTRACKS - XTRACKS];
    if (t < RT_DRUM_TRACKS + MTRACKS) return G.m_chan[t - RT_DRUM_TRACKS];
    return G.rt_m_chan[t - RT_DRUM_TRACKS - MTRACKS];
}
static inline void rt_set_track_channel(int t, uint8_t ch)
{
    if (t < 0 || t >= RT_TRACKS) return;
    if (t < DTRACKS) G.chan[t] = ch;
    else if (t < DTRACKS + XTRACKS) G.x_chan[t - DTRACKS] = ch;
    else if (t < RT_DRUM_TRACKS) G.rt_t_chan[t - DTRACKS - XTRACKS] = ch;
    else if (t < RT_DRUM_TRACKS + MTRACKS) G.m_chan[t - RT_DRUM_TRACKS] = ch;
    else G.rt_m_chan[t - RT_DRUM_TRACKS - MTRACKS] = ch;
}
static inline uint8_t *rt_track_lock_cc_p(int t)
{
    if (t < 0 || t >= RT_TRACKS) return NULL;
    if (t < DTRACKS) return &G.lock_cc[t];
    if (t < DTRACKS + XTRACKS) return &G.x_lock_cc[t - DTRACKS];
    if (t < RT_DRUM_TRACKS) return &G.rt_t_lock_cc[t - DTRACKS - XTRACKS];
    if (t < RT_DRUM_TRACKS + MTRACKS) return &G.lock_cc[DTRACKS + t - RT_DRUM_TRACKS];
    return &G.rt_m_lock_cc[t - RT_DRUM_TRACKS - MTRACKS];
}
static inline uint8_t *rt_track_level_p(int t)
{
    if (t < 0 || t >= RT_TRACKS) return NULL;
    if (t < DTRACKS) return &G.trk_lvl[t];
    if (t < DTRACKS + XTRACKS) return &G.x_trk_lvl[t - DTRACKS];
    if (t < RT_DRUM_TRACKS) return &G.rt_t_lvl[t - DTRACKS - XTRACKS];
    if (t < RT_DRUM_TRACKS + MTRACKS) return &G.trk_lvl[DTRACKS + t - RT_DRUM_TRACKS];
    return &G.rt_m_lvl[t - RT_DRUM_TRACKS - MTRACKS];
}
/* v0.40: SOLO (SHIFT + a row button in STEP, SHIFT + a pad in MUTE mode) = only the soloed tracks play; the mutes stay as
   they were underneath and come back when the solo ends (the MPC1000's rule). Never saved. */
static uint64_t solo_v;                              /* bit t = track t soloed; 0 = no solo */
static uint64_t mom_v;                               /* v0.41 MUTE mode: tracks held to be heard while a solo is on (instant) */
static uint64_t pend_flip[PATTERNS];                 /* queued mute flips belong to the pattern they were made in */
static uint64_t mute_blink_mask[PATTERNS];            /* previously active pads in an exclusive switch blink in column colour */
static uint64_t mute_white_mask[PATTERNS];            /* queued destination pads and direct queued mutes blink white */
static uint64_t pend_solo; static bool pend_solo_set;   /* ... and a solo change waiting */
static inline bool mute_bit(int t)                   /* saved mute bits use T1-T32, then M33-M56 */
{
    int rt = engine_step_track(t);
    return rt >= 0 && rt < RT_TRACKS && ((G.pat_mute[CURPAT] >> rt) & 1u);
}
static inline bool muted(int t) { return solo_v ? !((solo_v | mom_v) >> t & 1) : mute_bit(t); }   /* what plays: a solo wins */
static inline int rt_legacy_engine_track(int rt) { return steps_legacy_track_source(3, rt); }
static bool mute_due_for_pattern(int timing, uint32_t g, int pattern)
{
    if (timing == MT_PATTERN) {
        int steps = PAGE;
        for (int rt = 0; rt < RT_TRACKS; rt++)
            if (steps_track_used(pattern, rt) && rt_tlen(pattern, rt) > steps) steps = rt_tlen(pattern, rt);
        int period = ((steps + PAGE - 1) / PAGE) * PAGE;
        return g > 0 && g % (uint32_t)period == 0;
    }
    return mute_due(timing, g);
}
static inline bool rt_muted_at(int rt, int pattern, uint32_t g, bool use_pending)
{
    uint64_t solo = use_pending && pend_solo_set ? pend_solo : solo_v;
    int legacy = rt_legacy_engine_track(rt);
    if (solo) return legacy < 0 || !((solo | mom_v) & (UINT64_C(1) << legacy));
    bool m = ((G.pat_mute[pattern] >> rt) & 1u) != 0;
    return use_pending && mute_due_for_pattern(G.mute_timing % MT_N, g, pattern)
        ? m ^ (((pend_flip[pattern] >> rt) & 1u) != 0) : m;
}
static inline void toggle_mute(int t)
{
    int rt = engine_step_track(t);
    if (rt >= 0 && rt < RT_TRACKS) G.pat_mute[CURPAT] ^= UINT64_C(1) << rt;
}
/* The track on display row i (0-31): T1-T16, T17-T24, then M1-M8 (storage keeps M1-M8 at 16-23, where older saves have them). */
static inline int vtrack(int i) { return i < DTRACKS ? i : i < DTRACKS + XTRACKS ? i + MTRACKS : i - XTRACKS; }
/* STEP view uses storage-native order; vtrack() remains the legacy engine adapter. */
static int view_top;                                /* first visible track */
/* STEP rows mirror MUTE: the first track in a four-track block is at the bottom. */
static inline int step_view_track(int row) { int rt = view_top + (VIEW_ROWS - 1 - row); return row >= 0 && row < VIEW_ROWS && rt < RT_TRACKS ? rt : -1; }
static inline int step_view_len(int p, int rt) { return rt_tlen(p, rt); }
static inline int step_view_pos(int rt, uint32_t g) { int n = step_view_len(CURPAT, rt); return n ? (int)(g % (uint32_t)n) : 0; }
static inline bool step_view_muted(int rt) { return rt_muted_at(rt, CURPAT, 0, false); }
/* the note a step plays: a melodic step's own note, a drum track's note */
static inline uint8_t melodic_note(uint8_t n) { return n ? n : 60; }


/* Tracks are named by number only (T1-T16): what a note sounds like depends on where it's sent,
   so the firmware never guesses a drum name. Notes are shown as musical names (60 = C4). */
static const char *track_name_rt(int rt)
{
    static char nbuf[6];
    if (rt < 0 || rt >= RT_TRACKS) { nbuf[0] = '-'; nbuf[1] = 0; return nbuf; }
    int n = rt < RT_DRUM_TRACKS ? rt + 1 : rt - RT_DRUM_TRACKS + 33;
    nbuf[0] = rt < RT_DRUM_TRACKS ? 'T' : 'M';
    if (n >= 10) { nbuf[1] = (char)('0' + n / 10); nbuf[2] = (char)('0' + n % 10); nbuf[3] = 0; }
    else { nbuf[1] = (char)('0' + n); nbuf[2] = 0; }
    return nbuf;
}
static const char *track_name(int t) { return track_name_rt(engine_step_track(t)); }

static const char *const ROOT_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};   /* (v0.40d: one copy, the key page uses it too) */
static const char *note_name(uint8_t n)
{
    static char nbuf[6];
    const char *b = ROOT_NAME[n % 12];
    int k = 0, oct = n / 12 - 1;
    while (*b) nbuf[k++] = *b++;
    if (oct < 0) { nbuf[k++] = '-'; oct = -oct; }
    nbuf[k++] = (char)('0' + oct);
    nbuf[k] = 0;
    return nbuf;
}

/* step byte: bits 0-1 level, 2-3 probability (0 = 100 %, 1 = 75, 2 = 50, 3 = 25), 4-5 ratchet (0 = 1x .. 3 = 4x),
   6-7 gate (0 = 50 %, 1 = 75, 2 = 95, 3 = 25: zero stays the old half-step gate) */
static inline int step_prob(uint8_t b) { return b >> 2 & 3; }
static inline int step_ratchet(uint8_t b) { return (b >> 4 & 3) + 1; }
static const uint8_t PROB_PCT[4] = {100, 75, 50, 25};
static const uint8_t GATE_PCT[4] = {50, 75, 95, 25};
static const uint8_t GATE_RANK[4] = {1, 2, 3, 0};   /* code -> position short..long */
static const uint8_t GATE_CODE[4] = {3, 0, 1, 2};   /* position -> code */
static inline int step_gate(uint8_t b) { return GATE_PCT[b >> 6 & 3]; }

/* Chord shapes for knob 3 on page 2 (semitones above the step's note). Recording can store others.
   v0.43: up to 3 intervals, so the sevenths keep their 5th (they were root, 3rd, 7th). */
static const struct { const char *name; int8_t a, b, c; } CHORDS[] = {
    {"--", 0, 0, 0}, {"oct", 12, 0, 0}, {"5th", 7, 0, 0}, {"maj", 4, 7, 0}, {"min", 3, 7, 0}, {"sus2", 2, 7, 0}, {"sus4", 5, 7, 0},
    {"dim", 3, 6, 0}, {"aug", 4, 8, 0}, {"maj7", 4, 7, 11}, {"m7", 3, 7, 10}, {"7", 4, 7, 10}, {"5+oct", 7, 12, 0},
};
#define NCHORDS ((int)(sizeof CHORDS / sizeof CHORDS[0]))
static int chord_index(int8_t a, int8_t b, int8_t c) { for (int i = 0; i < NCHORDS; i++) if (CHORDS[i].a == a && CHORDS[i].b == b && CHORDS[i].c == c) return i; return -1; }

static uint32_t rng = 0x12345678u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

/* ---------- runtime state ---------- */

static uint32_t loop_last_us, loop_max_us;          /* v0.31: the main loop's longest pass (us), reported by 07 */
static int queued_pat = -1;                         /* pattern to switch to at the bar */
static bool bar_msgs;                               /* v0.30: host 0E 01 = send 0F at each bar start (off at power-on) */
static bool trkvol;                                 /* v0.23: STEP pressed again = one volume fader per track (4 rows) instead of the steps */
static int page;                                    /* visible step page */
static bool playing;
static uint8_t play_start_page;
static bool first_step_pending, skip_first_bar_transition;
static bool count_in_active;
static uint32_t count_in_start_us, count_in_beat_us;
static uint32_t gstep;                              /* steps played since the start; next step to play */
static bool cc_restore_pending[RT_TRACKS];             /* a CC step value is awaiting gate-end baseline restore */
static uint32_t cc_restore_at[RT_TRACKS];             /* microsecond deadline for each active CC step gate */
static bool cc_send_pending[RT_TRACKS];
static uint32_t cc_send_at[RT_TRACKS], cc_send_gate[RT_TRACKS];
static uint8_t cc_send_value[RT_TRACKS];
static bool has_played;                             /* false after a rewind: playheads hidden */
static uint32_t grid_us, step_start_us;
static int pending = -1;                            /* gstep whose (possibly swung) notes are still due */
static int clock_k = 6;
static bool ext_clock, ext_playing;
static uint32_t ext_last_ms, ext_ticks;
static char status_line[22] = "";
/* Brief status messages clear after BRIEF_MS; warnings remain until replaced. */
#define BRIEF_MS 2000u
static uint32_t brief_until;                        /* ms_ticks the brief message goes (0 = none) */
static const char *brief_msg;                       /* the brief message's text (a string literal) */
static int held_row = -1, held_row_t = -1;          /* row button held, and the track it was on when pressed */
/* v0.40: every step pad held down (ctl.h), so knobs / SELECT edit them all. held_pad / held_t / held_s = the NEWEST one
   (what the screen shows), -1 when none: always set by hold_sync() from the set, never by hand. */
static ctl_hold_t hold;
static int held_pad = -1;                           /* the newest held step pad (its pad number), and where it was: */
static int hold_view, hold_page, hold_pat;          /* if the view, page or pattern moves, the hold is dropped */
/* Song editor removed. */
static int held_t = -1, held_s = -1;               /* the newest held step (step settings) */
static void hold_sync(void)
{
    if (hold.n) { held_pad = hold.e[hold.n - 1].pad; held_t = hold.e[hold.n - 1].t; held_s = hold.e[hold.n - 1].s; }
    else held_pad = held_t = held_s = -1;
}
static void hold_clear(void) { ctl_hold_clear(&hold); hold_sync(); }   /* a held step pad no longer means anything */
/* Choose once per hold so releasing SHIFT cannot change what a turn does. */
enum { ROW_IDLE, ROW_SHIFT, ROW_TYPE };
static uint8_t row_knob4;
static int row_delta;                              /* cumulative change during this hold */
static bool held_row_turned;
static uint32_t held_row_ms;                        /* v0.49a: when the held row went down (held CTL_TAP_MS = not a tap) */
static uint8_t row_consumed;                        /* rows whose mute tap was counted when another row landed on them (ctl.h) */
static int row_trk[4];                              /* the track each row button was on when it went down (VIEW_ROWS rows) */
static uint32_t save_due;
static bool save_waiting_compact;
static int saving_kind = -1;                        /* record being written, -1 none */
static bool save_run;                               /* a save pass is in progress */
static bool dirty = true, dfu_requested;
/* v0.37d: m = a string literal, shorter than status_line */
static void status_brief(const char *m)
{
    strcpy(status_line, m);
    brief_msg = m;
    brief_until = ms_ticks + BRIEF_MS; if (!brief_until) brief_until = 1;
    dirty = true;
}
/* v0.39s: a plain loop: newlib's strcmp (its only caller was below) cost 734 bytes of flash */
static bool str_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
/* main loop: the brief message's time is up -> gone, if still on screen */
static void status_brief_tick(void)
{
    if (!brief_until || (int32_t)(ms_ticks - brief_until) < 0) return;
    brief_until = 0;
    if (brief_msg && str_eq(status_line, brief_msg)) { status_line[0] = 0; dirty = true; }
}
static bool save_force;                             /* save even with AUTOSAVE off (SAVE NOW, or the setting itself) */
static bool save_forced_run;                        /* the running save was a forced one (a retry / re-arm stays forced) */
static uint32_t save_lazy_due;                      /* settings changed while stopped: saved when this is due (0 = none) */
static uint8_t saves_global;                        /* settings records written since boot (mod 128; host status 07) */

/* the PI VU bars + the BROWSER menu (state; the code is below, after the text helpers) */
/* Retired PI VU settings remain reserved in the saved record to preserve its layout. */
static bool menu_on, menu_edit;
static int pop_kind;                                /* a big-number popup after a change: 1 tempo, 2 swing, 3 UNIVERSAL page (v0.49) */
static uint32_t pop_ms;
static int menu_sel, menu_grp;                      /* the selected row, and which menu page is open (0 = the top) */
static char menu_toast[22];
static uint32_t menu_toast_ms;

/* live play */
enum { MODE_STEP, MODE_FADER, MODE_UNI, MODE_MUTE, MODE_DRUM };
static int mode = MODE_STEP;
static bool mute_cc_view;
static uint8_t sonicell_selected_section = SONICELL_SECTION_MFX1;
static uint8_t sonicell_effect_types[SONICELL_SECTION_COUNT];
static bool sonicell_effect_type_valid[SONICELL_SECTION_COUNT];
static bool sonicell_effect_type_requested[SONICELL_SECTION_COUNT];
static uint8_t sonicell_effect_param_banks[SONICELL_SECTION_COUNT];
static int16_t sonicell_effect_params[SONICELL_SECTION_COUNT][SONICELL_EFFECT_PARAM_COUNT];
static bool sonicell_effect_param_valid[SONICELL_SECTION_COUNT][SONICELL_EFFECT_PARAM_COUNT];
static bool sonicell_effect_param_requested[SONICELL_SECTION_COUNT][SONICELL_EFFECT_PARAM_COUNT];
/* Compact SonicCell MFX parameter labels. Dictionary IDs are shared across effects;
   each effect stores one-byte indexes. Roland Owner's Manual parameter order, effects 00-65 only. */
static const char sonicell_mfx_param_pool[] =
    "\0LFREQ\0LGAIN\0M1FQ\0M1GN\0M1Q\0M2FQ\0M2GN\0M2Q\0HFREQ\0HGAIN\0LEVEL\0BAND1\0BAND2\0BAND3\0BAND4\0BAND5\0BAND6\0BAND7\0BAND8\0Q\0BSTLOW\0BSTMID\0BSTHIGH\0AP LOW SW\0AP LOW LVL\0AP MID SW\0AP MID LVL\0LB SW\0LB LVL\0BOOSTF\0BOOSTG\0BSTWID\0FILTER\0SLOPE\0CUTOFF\0RESO\0F GAIN\0MOD SW\0MOD WAVE\0RATE\0DEPTH\0ATTACK\0MANUAL\0PEAK\0SENS\0POLAR\0PHASE\0DRIVE SW\0DRIVE\0VOWEL1\0VOWEL2\0IN SYNC\0IN THR\0SPKR\0MICSET\0MIC LVL\0DIR LVL\0MIX\0MODE\0XFB\0LOW GN\0HIGH GN\0STEP RATE\0PAN\0SPEED\0FREQ\0BALANCE\0STEP 01\0STEP 02\0STEP 03\0STEP 04\0STEP 05\0STEP 06\0STEP 07\0STEP 08\0STEP 09\0STEP 10\0STEP 11\0STEP 12\0STEP 13\0STEP 14\0STEP 15\0STEP 16\0WF SLOW\0WF FAST\0WF ACC\0WF LEVEL\0TW SLOW\0TW FAST\0TW ACC\0TW LEVEL\0SEPARATION\0BRAKE\0WF UP\0WF DOWN\0TW UP\0TW DOWN\0SPREAD\0PRE DLY\0FEEDBACK\0PRE DEV\0DEPTH DEV\0PAN DEV\0CHOR RATE\0CHOR DEPTH\0TREM RATE\0TREM SEP\0TREM PHASE\0OUTPUT MODE\0SPLIT FREQ\0LOW PRE\0LOW RATE\0LOW DEPTH\0LOW PHASE\0LOW FB\0HIGH PRE\0HIGH RATE\0HIGH DEPTH\0HIGH PHASE\0HIGH FB\0LOW STEP\0HIGH STEP\0AMP TYPE\0TONE\0AMP SW\0PREAMP SW\0PREAMP TYPE\0PRE VOL\0PRE MASTER\0PRE GAIN\0PRE BASS\0PRE MID\0PRE TREB\0PRESENCE\0BRIGHT\0SPKR SW\0SPKR TYPE\0MIC SET\0MIC LEVEL\0DIRECT LVL\0THRESHOLD\0POST GAIN\0RELEASE\0RATIO\0HOLD\0DELAY L\0DELAY R\0PHASE L\0PHASE R\0FB MODE\0HF DAMP\0DELAY TIME\0DELAY1\0DLY1 FB\0DLY1 HF\0DELAY2\0DLY2 FB\0DLY2 HF\0RATE MODE\0DLY L MODE\0DLY R MODE\0DLY1 MODE\0DLY1 TIME\0DLY1 NOTE\0DLY2 MODE\0DLY2 TIME\0DLY2 NOTE\0DLY L MS\0DLY L NOTE\0DLY R MS\0DLY R NOTE\0RATE NOTE\0\0DELAY C\0DLY3 TIME\0DLY4 TIME\0DLY1 LVL\0DLY2 LVL\0DLY3 LVL\0DLY4 LVL\0DLY1 PAN\0DLY2 PAN\0DLY3 PAN\0DLY4 PAN\0REV TIME\0REV FB\0REV HF\0REV PAN\0REV LEVEL\0DLY HF\0SHUFFLE\0ACCEL\0PAN A\0PAN B\0LEVEL A\0LEVEL B\0W/P TYPE\0W/P LPF\0W/P LEVEL\0DISC TYPE\0DISC LPF\0DISC LEVEL\0HUM TYPE\0HUM LPF\0HUM LEVEL\0PRE FIL\0LOFI TYPE\0POST FIL\0POST CUTOFF\0RADIO DETUNE\0RADIO NOISE\0REPEAT RATE\0INTENSITY\0BASS\0TREBLE\0HEAD S PAN\0HEAD M PAN\0HEAD L PAN\0TAPE DIST\0WOW RATE\0WOW DEPTH\0ECHO LEVEL\0VOICE QUAL\0COARSE\0FINE\0SIGNAL DIST\0FREQ RANGE\0SCRATCH LVL\0DUST LVL\0HISS LVL\0TOTAL NOISE\0WOW\0FLUTTER\0RANDOM\0TOTAL WOW\0TYPE\0GATE TIME\0P1 COARSE\0P1 FINE\0P1 DELAY\0P1 FB\0P1 PAN\0P1 LEVEL\0P2 COARSE\0P2 FINE\0P2 DELAY\0P2 FB\0P2 PAN\0P2 LEVEL";
static const uint16_t sonicell_mfx_param_offsets[250] = {
    0, 1, 7, 13, 18, 23, 27, 32, 37, 41, 47, 53,
    59, 65, 71, 77, 83, 89, 95, 101, 107, 109, 116, 123,
    131, 141, 152, 162, 173, 179, 186, 193, 200, 207, 214, 220,
    227, 232, 239, 246, 255, 260, 266, 273, 280, 285, 290, 296,
    302, 311, 317, 324, 331, 339, 346, 351, 358, 366, 374, 378,
    383, 387, 394, 402, 412, 416, 422, 427, 435, 443, 451, 459,
    467, 475, 483, 491, 499, 507, 515, 523, 531, 539, 547, 555,
    563, 571, 579, 586, 595, 603, 611, 618, 627, 638, 644, 650,
    658, 664, 672, 679, 687, 696, 704, 714, 722, 732, 743, 753,
    762, 773, 785, 796, 804, 813, 823, 833, 840, 849, 859, 870,
    881, 889, 898, 908, 917, 922, 929, 939, 951, 959, 970, 979,
    988, 996, 1005, 1014, 1021, 1029, 1039, 1047, 1057, 1068, 1078, 1088,
    1096, 1102, 1107, 1115, 1123, 1131, 1139, 1147, 1155, 1166, 1173, 1181,
    1189, 1196, 1204, 1212, 1222, 1233, 1244, 1254, 1264, 1274, 1284, 1294,
    1304, 1313, 1324, 1333, 1344, 1354, 1355, 1363, 1373, 1383, 1392, 1401,
    1410, 1419, 1428, 1437, 1446, 1455, 1464, 1471, 1478, 1486, 1496, 1503,
    1511, 1517, 1523, 1529, 1537, 1545, 1554, 1562, 1572, 1582, 1591, 1602,
    1611, 1619, 1629, 1637, 1647, 1656, 1668, 1681, 1693, 1705, 1715, 1720,
    1727, 1738, 1749, 1760, 1770, 1779, 1789, 1800, 1811, 1818, 1823, 1835,
    1846, 1858, 1867, 1876, 1888, 1892, 1900, 1907, 1917, 1922, 1932, 1942,
    1950, 1959, 1965, 1972, 1981, 1991, 1999, 2008, 2014, 2021
};
#define MFX_L(x) ((uint8_t)(x))
static const uint8_t sonicell_mfx_param_map[66][SONICELL_EFFECT_PARAM_COUNT] = {
    [1] = {MFX_L(1),MFX_L(2),MFX_L(3),MFX_L(4),MFX_L(5),MFX_L(6),MFX_L(7),MFX_L(8),MFX_L(9),MFX_L(10),MFX_L(11)},
    [2] = {MFX_L(12),MFX_L(13),MFX_L(14),MFX_L(15),MFX_L(16),MFX_L(17),MFX_L(18),MFX_L(19),MFX_L(20),MFX_L(11)},
    [3] = {MFX_L(21),MFX_L(22),MFX_L(23),MFX_L(24),MFX_L(25),MFX_L(26),MFX_L(27),MFX_L(28),MFX_L(29),MFX_L(11)},
    [4] = {MFX_L(30),MFX_L(31),MFX_L(32),MFX_L(61),MFX_L(62),MFX_L(11)},
    [5] = {MFX_L(33),MFX_L(34),MFX_L(35),MFX_L(36),MFX_L(37),MFX_L(38),MFX_L(39),MFX_L(40),MFX_L(41),MFX_L(42),MFX_L(11)},
    [6] = {MFX_L(68),MFX_L(69),MFX_L(70),MFX_L(71),MFX_L(72),MFX_L(73),MFX_L(74),MFX_L(75),MFX_L(76),MFX_L(77),MFX_L(78),MFX_L(79),MFX_L(80),MFX_L(81),MFX_L(82),MFX_L(83)},
    [7] = {MFX_L(45),MFX_L(58),MFX_L(61),MFX_L(62),MFX_L(11)},
    [8] = {MFX_L(33),MFX_L(43),MFX_L(44),MFX_L(45),MFX_L(46),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(61),MFX_L(62),MFX_L(11)},
    [9] = {MFX_L(48),MFX_L(49),MFX_L(50),MFX_L(51),MFX_L(40),MFX_L(41),MFX_L(52),MFX_L(53),MFX_L(43),MFX_L(61),MFX_L(62),MFX_L(64),MFX_L(11)},
    [10] = {MFX_L(54),MFX_L(55),MFX_L(56),MFX_L(57),MFX_L(11)},
    [11] = {MFX_L(59),MFX_L(43),MFX_L(40),MFX_L(41),MFX_L(46),MFX_L(36),MFX_L(60),MFX_L(58),MFX_L(61),MFX_L(62),MFX_L(11)},
    [12] = {MFX_L(59),MFX_L(43),MFX_L(40),MFX_L(41),MFX_L(46),MFX_L(36),MFX_L(60),MFX_L(63),MFX_L(58),MFX_L(61),MFX_L(62),MFX_L(11)},
    [13] = {MFX_L(59),MFX_L(43),MFX_L(40),MFX_L(41),MFX_L(36),MFX_L(58),MFX_L(64),MFX_L(61),MFX_L(62),MFX_L(11)},
    [14] = {MFX_L(59),MFX_L(65),MFX_L(36),MFX_L(58),MFX_L(64),MFX_L(61),MFX_L(62),MFX_L(11)},
    [15] = {MFX_L(66),MFX_L(45),MFX_L(46),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [16] = {MFX_L(68),MFX_L(69),MFX_L(70),MFX_L(71),MFX_L(72),MFX_L(73),MFX_L(74),MFX_L(75),MFX_L(76),MFX_L(77),MFX_L(78),MFX_L(79),MFX_L(80),MFX_L(81),MFX_L(82),MFX_L(83)},
    [17] = {MFX_L(39),MFX_L(40),MFX_L(41),MFX_L(61),MFX_L(62),MFX_L(11)},
    [18] = {MFX_L(39),MFX_L(40),MFX_L(41),MFX_L(61),MFX_L(62),MFX_L(11)},
    [19] = {MFX_L(68),MFX_L(69),MFX_L(70),MFX_L(71),MFX_L(72),MFX_L(73),MFX_L(74),MFX_L(75),MFX_L(76),MFX_L(77),MFX_L(78),MFX_L(79),MFX_L(80),MFX_L(81),MFX_L(82),MFX_L(83)},
    [20] = {MFX_L(68),MFX_L(69),MFX_L(70),MFX_L(71),MFX_L(72),MFX_L(73),MFX_L(74),MFX_L(75),MFX_L(76),MFX_L(77),MFX_L(78),MFX_L(79),MFX_L(80),MFX_L(81),MFX_L(82),MFX_L(83)},
    [21] = {MFX_L(65),MFX_L(84),MFX_L(85),MFX_L(86),MFX_L(87),MFX_L(88),MFX_L(89),MFX_L(90),MFX_L(91),MFX_L(92),MFX_L(11)},
    [22] = {MFX_L(65),MFX_L(93),MFX_L(84),MFX_L(85),MFX_L(94),MFX_L(95),MFX_L(87),MFX_L(88),MFX_L(89),MFX_L(96),MFX_L(97),MFX_L(91),MFX_L(98),MFX_L(61),MFX_L(62),MFX_L(11)},
    [23] = {MFX_L(33),MFX_L(35),MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [24] = {MFX_L(33),MFX_L(35),MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(100),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [25] = {MFX_L(33),MFX_L(35),MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(100),MFX_L(63),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [26] = {MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(101),MFX_L(102),MFX_L(103),MFX_L(67),MFX_L(11)},
    [27] = {MFX_L(99),MFX_L(104),MFX_L(105),MFX_L(106),MFX_L(107),MFX_L(108),MFX_L(67),MFX_L(11)},
    [28] = {MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [29] = {MFX_L(33),MFX_L(35),MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(109),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [30] = {MFX_L(33),MFX_L(35),MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(100),MFX_L(109),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [31] = {MFX_L(33),MFX_L(35),MFX_L(99),MFX_L(40),MFX_L(41),MFX_L(47),MFX_L(100),MFX_L(63),MFX_L(109),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [32] = {MFX_L(110),MFX_L(111),MFX_L(112),MFX_L(113),MFX_L(114),MFX_L(116),MFX_L(117),MFX_L(118),MFX_L(119),MFX_L(67),MFX_L(11)},
    [33] = {MFX_L(110),MFX_L(111),MFX_L(112),MFX_L(113),MFX_L(114),MFX_L(115),MFX_L(116),MFX_L(117),MFX_L(118),MFX_L(119),MFX_L(120),MFX_L(67),MFX_L(11)},
    [34] = {MFX_L(110),MFX_L(111),MFX_L(112),MFX_L(113),MFX_L(114),MFX_L(115),MFX_L(121),MFX_L(116),MFX_L(117),MFX_L(118),MFX_L(119),MFX_L(120),MFX_L(122),MFX_L(67),MFX_L(11)},
    [35] = {MFX_L(49),MFX_L(123),MFX_L(61),MFX_L(62),MFX_L(64),MFX_L(11)},
    [36] = {MFX_L(49),MFX_L(123),MFX_L(61),MFX_L(62),MFX_L(64),MFX_L(11)},
    [37] = {MFX_L(49),MFX_L(124),MFX_L(125),MFX_L(123),MFX_L(61),MFX_L(62),MFX_L(64),MFX_L(11)},
    [38] = {MFX_L(49),MFX_L(124),MFX_L(125),MFX_L(123),MFX_L(61),MFX_L(62),MFX_L(64),MFX_L(11)},
    [39] = {MFX_L(126),MFX_L(127),MFX_L(128),MFX_L(129),MFX_L(130),MFX_L(131),MFX_L(132),MFX_L(133),MFX_L(134),MFX_L(135),MFX_L(136),MFX_L(137),MFX_L(138),MFX_L(139),MFX_L(140),MFX_L(64)},
    [40] = {MFX_L(42),MFX_L(141),MFX_L(142),MFX_L(61),MFX_L(62),MFX_L(11)},
    [41] = {MFX_L(143),MFX_L(141),MFX_L(144),MFX_L(142),MFX_L(61),MFX_L(62),MFX_L(11)},
    [42] = {MFX_L(141),MFX_L(59),MFX_L(42),MFX_L(145),MFX_L(143),MFX_L(67),MFX_L(11)},
    [43] = {MFX_L(146),MFX_L(147),MFX_L(148),MFX_L(149),MFX_L(150),MFX_L(100),MFX_L(151),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [44] = {MFX_L(152),MFX_L(47),MFX_L(100),MFX_L(151),MFX_L(64),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [45] = {MFX_L(162),MFX_L(163),MFX_L(164),MFX_L(154),MFX_L(155),MFX_L(165),MFX_L(166),MFX_L(167),MFX_L(157),MFX_L(158),MFX_L(64),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [46] = {MFX_L(160),MFX_L(168),MFX_L(169),MFX_L(161),MFX_L(170),MFX_L(171),MFX_L(150),MFX_L(100),MFX_L(151),MFX_L(159),MFX_L(40),MFX_L(172),MFX_L(41),MFX_L(47),MFX_L(61),MFX_L(62)},
    [47] = {MFX_L(146),MFX_L(147),MFX_L(174),MFX_L(100),MFX_L(151),MFX_L(177),MFX_L(178),MFX_L(179),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [48] = {MFX_L(163),MFX_L(166),MFX_L(175),MFX_L(176),MFX_L(100),MFX_L(151),MFX_L(177),MFX_L(178),MFX_L(179),MFX_L(180),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [49] = {MFX_L(163),MFX_L(166),MFX_L(175),MFX_L(176),MFX_L(100),MFX_L(151),MFX_L(181),MFX_L(182),MFX_L(183),MFX_L(184),MFX_L(177),MFX_L(178),MFX_L(179),MFX_L(180),MFX_L(61),MFX_L(62)},
    [50] = {MFX_L(141),MFX_L(185),MFX_L(186),MFX_L(187),MFX_L(188),MFX_L(189),MFX_L(163),MFX_L(166),MFX_L(175),MFX_L(154),MFX_L(190),MFX_L(181),MFX_L(182),MFX_L(177),MFX_L(178),MFX_L(61)},
    [51] = {MFX_L(152),MFX_L(191),MFX_L(192),MFX_L(100),MFX_L(151),MFX_L(193),MFX_L(194),MFX_L(195),MFX_L(196),MFX_L(61),MFX_L(62)},
    [52] = {MFX_L(146),MFX_L(147),MFX_L(174),MFX_L(100),MFX_L(151),MFX_L(177),MFX_L(178),MFX_L(179),MFX_L(109),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [53] = {MFX_L(152),MFX_L(192),MFX_L(100),MFX_L(151),MFX_L(64),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [54] = {MFX_L(152),MFX_L(192),MFX_L(100),MFX_L(151),MFX_L(64),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [55] = {MFX_L(59),MFX_L(212),MFX_L(213),MFX_L(214),MFX_L(215),MFX_L(216),MFX_L(217),MFX_L(218),MFX_L(219),MFX_L(220),MFX_L(221),MFX_L(222),MFX_L(140),MFX_L(11)},
    [56] = {MFX_L(207),MFX_L(33),MFX_L(35),MFX_L(197),MFX_L(198),MFX_L(199),MFX_L(200),MFX_L(201),MFX_L(202),MFX_L(203),MFX_L(204),MFX_L(205),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [57] = {MFX_L(206),MFX_L(207),MFX_L(208),MFX_L(209),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [58] = {MFX_L(207),MFX_L(33),MFX_L(35),MFX_L(210),MFX_L(211),MFX_L(67),MFX_L(11)},
    [59] = {MFX_L(223),MFX_L(215),MFX_L(67),MFX_L(11)},
    [60] = {MFX_L(228),MFX_L(229),MFX_L(200),MFX_L(230),MFX_L(231),MFX_L(232),MFX_L(233),MFX_L(234),MFX_L(235),MFX_L(236),MFX_L(237),MFX_L(67),MFX_L(11)},
    [61] = {MFX_L(224),MFX_L(225),MFX_L(152),MFX_L(100),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [62] = {MFX_L(238),MFX_L(239),MFX_L(240),MFX_L(241),MFX_L(242),MFX_L(243),MFX_L(244),MFX_L(245),MFX_L(246),MFX_L(247),MFX_L(248),MFX_L(249),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [63] = {MFX_L(68),MFX_L(69),MFX_L(70),MFX_L(71),MFX_L(72),MFX_L(73),MFX_L(74),MFX_L(75),MFX_L(76),MFX_L(77),MFX_L(78),MFX_L(79),MFX_L(80),MFX_L(81),MFX_L(82),MFX_L(83)},
    [64] = {MFX_L(226),MFX_L(99),MFX_L(185),MFX_L(151),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
    [65] = {MFX_L(226),MFX_L(99),MFX_L(227),MFX_L(61),MFX_L(62),MFX_L(67),MFX_L(11)},
};
#undef MFX_L

/* Effects without a complete supported map remain blank. Step-sequence effects expose
   their 16 editable step slots here; sequence-wide controls beyond those slots are not
   represented by the current 16-parameter UI buffer. */
static const uint8_t sonicell_mfx_param_count[66] = {[1] = 11u, [2] = 10u, [3] = 10u, [4] = 6u, [5] = 11u, [6] = 16u, [7] = 5u, [8] = 11u, [9] = 13u, [10] = 5u, [11] = 11u, [12] = 12u, [13] = 10u, [14] = 8u, [15] = 7u, [16] = 16u, [17] = 6u, [18] = 6u, [19] = 16u, [20] = 16u, [21] = 11u, [22] = 16u, [23] = 10u, [24] = 11u, [25] = 12u, [26] = 8u, [27] = 8u, [28] = 8u, [29] = 11u, [30] = 12u, [31] = 13u, [32] = 11u, [33] = 13u, [34] = 15u, [35] = 6u, [36] = 6u, [37] = 8u, [38] = 8u, [39] = 16u, [40] = 6u, [41] = 7u, [42] = 7u, [43] = 11u, [44] = 9u, [45] = 15u, [46] = 16u, [47] = 12u, [48] = 14u, [49] = 16u, [50] = 16u, [51] = 11u, [52] = 13u, [53] = 9u, [54] = 9u, [55] = 14u, [56] = 16u, [57] = 8u, [58] = 7u, [59] = 4u, [60] = 13u, [61] = 8u, [62] = 16u, [63] = 16u, [64] = 8u, [65] = 7u };
static const char *sonicell_mfx_param_label(unsigned type, unsigned parameter)
{
    if (type >= 66u || parameter >= SONICELL_EFFECT_PARAM_COUNT ||
        parameter >= sonicell_mfx_param_count[type]) return "";
    uint8_t id = sonicell_mfx_param_map[type][parameter];
    if (!id || id >= sizeof sonicell_mfx_param_offsets / sizeof sonicell_mfx_param_offsets[0]) return "";
    return sonicell_mfx_param_pool + sonicell_mfx_param_offsets[id];
}
static const char *const sonicell_mfx_names[66] = {
    "THRU", /* 00 */
    "EQUALIZER", /* 01 */
    "SPECTRUM", /* 02 */
    "ISOLATOR", /* 03 */
    "LOW BOOST", /* 04 */
    "SUPER FILTER", /* 05 */
    "STEP FILTER", /* 06 */
    "ENHANCER", /* 07 */
    "AUTO WAH", /* 08 */
    "HUMANIZER", /* 09 */
    "SPEAKER SIM", /* 10 */
    "PHASER", /* 11 */
    "STEP PHASER", /* 12 */
    "MLT STG PHASER", /* 13 */
    "INFINITE PHASER", /* 14 */
    "RING MOD", /* 15 */
    "STEP RING MOD", /* 16 */
    "TREMOLO", /* 17 */
    "AUTO PAN", /* 18 */
    "STEP PAN", /* 19 */
    "SLICER", /* 20 */
    "ROTARY", /* 21 */
    "VK ROTARY", /* 22 */
    "CHORUS", /* 23 */
    "FLANGER", /* 24 */
    "STEP FLANGER", /* 25 */
    "HEXA-CHORUS", /* 26 */
    "TREMOLO CHO", /* 27 */
    "SPACE-D", /* 28 */
    "3D CHORUS", /* 29 */
    "3D FLANGER", /* 30 */
    "3D STEP FLN", /* 31 */
    "2BAND CHORUS", /* 32 */
    "2BAND FLANGER", /* 33 */
    "2BAND STEP FLN", /* 34 */
    "OVERDRIVE", /* 35 */
    "DISTORTION", /* 36 */
    "VS OVERDRIVE", /* 37 */
    "VS DISTORTION", /* 38 */
    "GUITAR AMP", /* 39 */
    "COMPRESSOR", /* 40 */
    "LIMITER", /* 41 */
    "GATE", /* 42 */
    "DELAY", /* 43 */
    "LONG DELAY", /* 44 */
    "SERIAL DELAY", /* 45 */
    "MOD DELAY", /* 46 */
    "3TAP PAN DLY", /* 47 */
    "4TAP PAN DLY", /* 48 */
    "MULTI TAP DLY", /* 49 */
    "REVERSE DLY", /* 50 */
    "SHUFFLE DLY", /* 51 */
    "3D DELAY", /* 52 */
    "TIME CTRL DLY", /* 53 */
    "LONG T CTRL", /* 54 */
    "TAPE ECHO", /* 55 */
    "LOFI NOISE", /* 56 */
    "LOFI COMP", /* 57 */
    "LOFI RADIO", /* 58 */
    "TELEPHONE", /* 59 */
    "PHONOGRAPH", /* 60 */
    "PITCH SHIFT", /* 61 */
    "2VOI PCH SHIFT", /* 62 */
    "STEP PCH SHIFT", /* 63 */
    "REVERB", /* 64 */
    "GATED REVERB" /* 65 */
};

#define LIVE_VEL pad_velocity()                 /* v0.42: was a fixed 100 */
#define LIVE_ACCENT 127
static bool ps_down, ps_used;                       /* v0.45 PATTERN/SONG held on the launcher / pattern pads tapped meanwhile (= a chain, not a switch) */
static bool audition_on;   /* SELECT push in STEP, session only */
static bool accent_on;                              /* v0.45 ACCENT mode (SHIFT + STEP, the Fire's printed ACCENT; the owner: it replaces SHIFT +
                                                       pad): live pads play accent, new steps go in as accents. RAM */
static struct { uint8_t note, chan; bool on, cc; uint8_t off; } live[64];   /* what each pad's press sent, so its release matches */
/* v0.36: the ORC pads page (the 0A / 0B pad surface, v0.19-v0.35) is gone (the owner 2026-11-12: "an orc page that does
   nothing"; ORC mode replaced it). 0A / 0B are still accepted and ignored so an older ORC does no harm; 07 reports 0, 0
   where it reported the surface. The old surface command is now ignored. */
static bool pick_on;                                /* v0.48 (the owner): ALT + tap picked a DRUM group / a CHORD section; it stays
                                                       picked (pads dimmed; SELECT, GRID, knobs edit it) until SELECT is pushed */
/* MUTE patch browser: SAVED is first in the synthesis list; rhythm groups have their own list. */
static bool patch_view, patch_rhythm_active;
static uint8_t patch_synth_sel, patch_rhythm_sel;
static uint16_t patch_index = 1;
static int patch_target_track = -1;
static uint8_t m_cur[RT_MEL_TRACKS];             /* current note for each M33-M56 storage track */
static uint32_t flash_ms[RT_TRACKS];                   /* DRUM mode: when the sequencer last played each track */
static bool rec_arm;
static bool rec_arm_before_key;
static int armed_track = -1; /* storage index: T1-T32 = 0-31, M33-M56 = 32-55 */
static int arm_row_gesture = -1;
static int held_mute_track = -1; /* storage-native track index (0-55) */
static uint8_t mute_pat_page; /* visible MUTE launcher bank: 8 patterns per page */
static bool held_mute_used;
static bool held_mute_pending;
static uint32_t held_mute_ms;
static int mute_copy_track_src = -1, mute_copy_pat_src = -1, mute_pat_pending = -1; /* MUTE copy source / deferred pattern tap */
static int mute_copy_track_src_pat = -1, mute_copy_track_dst_pat = -1;
static uint32_t mute_copy_pat_ms;
static uint8_t mute_pat_action;
static bool mute_pat_recolour_used;
static int pat_live_cc = -1, pat_live_value;
static uint32_t pat_live_cc_ms;
static uint32_t mute_snapshot_save_until, mute_snapshot_recall_until;
static bool mute_snapshot_recall_pending;
static int32_t rec_skip[RT_TRACKS];                    /* gstep + 1 whose note this track skips (just recorded early) */
static uint32_t ext_step_at, ext_even_at, ext_step_len;   /* external clock: last step's time, last even step's, step length (us) */
#define MAXFADERS 112
static int fad_top;                                 /* first visible fader */
static int perf_last = MODE_FADER;
static bool trkvol_last;                            /* v0.49b: STEP reopens the track faders if they were up */
typedef struct { int n; int *top; } fset_t;
static fset_t fset(void)
{
    fset_t s = {G.fad_n, &fad_top};
    return s;
}
static bool fader_mode(void) { return mode == MODE_FADER; }
static uint32_t perform_down_ms;                    /* a short press of PERFORM = faders, a hold = FILL */
static const uint8_t FAD_RGB[16][3] = {             /* fader colours, R,G,B brightness 0-7 */
    {7, 0, 0}, {7, 2, 0}, {7, 4, 0}, {6, 6, 0}, {3, 7, 0}, {0, 7, 0}, {0, 7, 3}, {0, 6, 5},
    {0, 5, 7}, {0, 3, 7}, {0, 0, 7}, {3, 0, 7}, {5, 0, 7}, {7, 0, 6}, {7, 2, 4}, {6, 6, 6},
};
static const char *const FAD_COL_NAME[16] = {"red", "orange", "amber", "yellow", "lime", "green", "mint", "teal",
    "cyan", "sky", "blue", "indigo", "purple", "magenta", "pink", "white"};
static int knob_page;
static int pat_btn = -1;                            /* PATTERN up/down being held for the picker (its input), -1 none */
static bool picker_used;                            /* a pattern was tapped / recoloured during this hold */
static uint32_t pat_down_ms;                        /* when it was pressed: the picker shows after 0.2 s */
static int picker_sel;                              /* the pattern knob 1 recolours */                               /* step knobs: 0 = ratchet/chance/note/timing, 1 = condition/lock/chord/gate */
static held_notes_t held_notes[RT_TRACKS];             /* notes a TIE / SLIDE step is holding (play.c) */
static int rec_chord_t = -1; static uint32_t rec_chord_g;   /* NOTE-mode recording: notes on the same step form a chord */
/* v0.49 REC RECORDS WHAT WAS PLAYED: a recorded melodic note waits here until it is let go (its pad, or its note-off on
   FLAME seq), then its step gets how long it was held (rec_finish). key = pad + 1 (1-64), or REC_KEY_MIDI(channel 0-15,
   note) (0x800 and up: never a pad, and every channel its own). */
#define NRECP 16
#define REC_KEY_MIDI(c, n) ((uint16_t)(0x800u | (uint16_t)(c) << 7 | (n)))
static struct { uint32_t on_us; uint16_t key; uint8_t t, p, s, note; } recp[NRECP];
static void rec_finish(int i, uint32_t now);
static bool ext_odd_due;                            /* external clock: the swung (odd) step of this pair hasn't played */
static uint32_t held_since[RT_TRACKS];                 /* step a TIE / SLIDE hold began (a hold lasts at most one loop) */

static int kctx(void);                              /* (below, with the knob banks) */
static uint8_t *kc_bank(int c);

/* A save reads the live data, so an edit to the record being written cancels it (it never counts);
   the save runs again 3 s after the last edit. */
static void save_soon(void) { save_due = ms_ticks + 3000; if (!save_due) save_due = 1; }
/* A pattern save reads the live steps, so an edit to that pattern cancels it (it never counts) and
   queues it again. (The settings record is written from a snapshot, so nothing cancels it.) */
static void cancel_save_of(int kind)
{
    if (store2_busy_kind() != kind) return;
    store2_cancel(); saving_kind = -1; save_run = false;
    if (kind >= KIND_PAT(0)) pat_dirty |= (uint32_t)(1u << (kind - KIND_PAT(0)));
    if (save_forced_run) save_force = true;         /* a SAVE NOW that was cut short still saves with AUTOSAVE off */
    if (!save_due) save_soon();
}
static void edited_pattern(int p) { cancel_save_of(KIND_PAT(p)); pat_dirty |= (uint32_t)(1u << p); save_soon(); }
static void edited_global(void) { global_dirty = true; save_soon(); }
/* Moving around (pattern choice, mutes, octave, song on/off ...) and live-play gestures (tempo, swing,
   clock out, recorded hits): remembered with the next save, but doesn't start one by itself while
   playing. STOP starts one if anything is waiting (a calm moment). While STOPPED nothing may come
   (a tempo set before pressing PLAY, a light show picked), so a change then is saved
   CTL_LAZY_SAVE_MS after the LAST such change. */
static void touched_lazy(void) { if (!playing && !ext_playing) save_lazy_due = ctl_lazy_arm(ms_ticks); }
static void touched_global(void) { global_dirty = true; touched_lazy(); }
static inline int trk_level(int t) { return ctl_trk_level(*trk_lvl_p(t)); }
static ctl_tap_t tap_state;
/* ALT + STEP (v0.24): tap the beat; 2 taps set the tempo, more refine it (ctl_tap). */
static void tap_tempo(void)
{
    if (ext_clock) return;                          /* an external clock owns the tempo */
    int b = ctl_tap(&tap_state, ms_ticks);
    if (b) { BPM = (uint16_t)b; touched_global(); pop_kind = 1; pop_ms = ms_ticks; }   /* the big tempo number, like SHIFT + SELECT */
    dirty = true;
}
/* STEP's 56-track faders address storage-native tracks directly. */
static void rt_trk_level_set(int rt, int lv)
{
    if (rt < 0 || rt >= RT_TRACKS) return;
    lv = lv < 0 ? 0 : lv > 127 ? 127 : lv;
    uint8_t *p = rt_track_level_p(rt);
    if (!p || rt_track_level(rt) == lv) return;
    *p = ctl_trk_store(lv);
    touched_global();
    dirty = true;
}
/* Same for a pattern: a save of it that is mid-write reads live data, so it is cancelled (it never
   counts); the pattern then waits for the next save instead of re-arming the timer. */
static void touched_pattern(int p)
{
    
    if (store2_busy_kind() == KIND_PAT(p)) { store2_cancel(); saving_kind = -1; save_run = false; }
    pat_dirty |= (uint32_t)(1u << p);
    touched_lazy();
}
/* Anything waiting: save it now-ish (STOP, and STOP while lights run, which shows the next show instead). */
static void commit_pending(void)
{
    save_lazy_due = 0;
    if ((global_dirty || (pat_dirty & ~pat_stuck) || uni_dirty()) && !save_due && !save_run) save_soon();
}
static void pool_full(void) { memcpy(status_line, "full", 5); dirty = true; }   /* the step pool is out of room */


/* Pattern colours: empty patterns stay grey until the user explicitly assigns a colour. */
static int pat_col_idx(int p) { return G.pat_col[p] ? (G.pat_col[p] - 1) & 15 : p % 16; }
static bool pat_empty(int p) { return steps_pattern_size(p) == 0; }
static void pat_rgb(int p, int k, int *R, int *Gn, int *B)   /* brightness k 1-7; uncoloured empty = grey */
{
    if (pat_empty(p) && !G.pat_col[p]) { *R = *Gn = *B = k > 3 ? 3 : 1; return; }
    const uint8_t *rgb = FAD_RGB[pat_col_idx(p)];
    *R = (rgb[0] * k + 6) / 7; *Gn = (rgb[1] * k + 6) / 7; *B = (rgb[2] * k + 6) / 7;
}
static void pat_recolour(int p, int d)
{
    if (p < 0 || p >= PATTERNS) return;
    int k = pat_col_idx(p) + d;
    G.pat_col[p] = (uint8_t)((k < 0 ? 0 : k > 15 ? 15 : k) + 1);
    edited_global();
    dirty = true;
}
static inline uint8_t pad_velocity(void) { return G.pad_vel >= 1 && G.pad_vel <= 127 ? G.pad_vel : 100; }   /* v0.42 */
static bool picker_on(void) { return pat_btn >= 0 && fire_held(pat_btn) && ms_ticks - pat_down_ms >= 200; }
/* v0.40f: a row (mute) button held over the steps in STEP mode: ALT clears that track in this pattern (ALT blinks) */
static bool row_clear_ok(void) { return held_row >= 0 && mode == MODE_STEP  && !trkvol && !picker_on(); }

#define NOFFS 129
#define PREVIEW (NOFFS - 1)   /* one separate off slot for the edit preview */
#define NRATQ 128
/* v0.39s: the 32-bit times first, so the bytes pack behind them (12 -> 8 and 16 -> 12 bytes an entry: 1 KB of RAM) */
static struct { uint32_t at_us; uint8_t note, chan; bool live; uint8_t tk1; } offs[NOFFS];   /* v0.41 tk1 = its track + 1 (choke groups) */
static struct { uint32_t at_us, gate_us; uint8_t note, chan, vel, tk1; } ratq[NRATQ];   /* later ratchet hits; tk1 = track + 1, 0 = free */
_Static_assert(sizeof offs[0] == 8 && sizeof ratq[0] == 12, "the queues stay packed");

static void add_off(uint8_t note, uint8_t ch, uint32_t at, uint8_t tk1)
{
    for (int i = 0; i < PREVIEW; i++)
        if (!offs[i].live) { offs[i].note = note; offs[i].chan = ch; offs[i].at_us = at; offs[i].live = true; offs[i].tk1 = tk1; return; }
}

static void midi_send3(uint8_t a, uint8_t b, uint8_t c)
{
    if (!tud_midi_mounted()) return;
    uint8_t m[3] = {a, b, c};
    (void)tud_midi_stream_write(0, m, 3);
}
static void midi_send2(uint8_t a, uint8_t b)
{
    if (!tud_midi_mounted()) return;
    uint8_t m[2] = {a, b};
    (void)tud_midi_stream_write(0, m, 2);
}
/* A real-time byte (clock F8, start FA, continue FB, stop FC) as its own USB-MIDI packet, CIN 0xF
   (single byte). TinyUSB's stream_write packs it as CIN 0x5 (SysEx end / system common): Windows
   decodes that, but the Kenton USB MIDI host dropped every one (2026-10-23, measured on the DIN). */
static void midi_send1(uint8_t a)
{
    if (!tud_midi_mounted()) return;
    const uint8_t pkt[4] = {0x0F, a, 0, 0};
    tud_midi_packet_write(pkt);
}

/* ---------- UNIVERSAL mode (v0.31): pages of pads + knobs stored ON THE FIRE (uni.h) ----------
   The pages live in flash only (store2 kinds 49-56; RAM has no room for them). An edit made on the Fire is a PATCH slot
   in RAM (uni_ps) that the pads use at once; the saver writes the page with its patches applied, read through a cursor
   (O(1) per flash word). A host write streams into flash as the chunks arrive (uw, uni_poll). Knob values, toggle
   states and latched notes are RAM only (not saved). Every lookup the main loop makes is O(1) (the index) or a cached
   number (uni_cache): nothing here walks a page per word, per pad or per knob detent (review 2026-10-27). */
#define UNI_LAYER_BTN IN_SHIFT                      /* held = each pad's second assignment (the owner: one constant, so ALT is a one-line change) */
#define UNI_EDIT_BTN IN_ALT                         /* held = edit what you touch */
#define UNI_ALL ((1u << US_EDIT) | (1u << US_PEND) | (1u << US_SAVE))
static const uint8_t UNI_EMPTY[UNI_HDR] = {UNI_VER, ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
static const int UNI_ID[UNI_PAGES] = {0, 1, 2, 3, 4, 5, 6, 7};
static uni_patch_t uni_ps[UNI_SLOTS];               /* edits made on the Fire, until saved */
static uint8_t uni_ix[UNI_KEYS];                    /* entry number of every key (base, SHIFT, knob) in the page uni_ix_* was built from */
static const uint8_t *uni_ix_rec; static uint32_t uni_ix_len, uni_ix_gen; static int uni_ix_page = -1;
static uint32_t uni_gen;                            /* +1 on every page record written and every compaction (the index rebuilds) */
static uint16_t uni_pver[UNI_PAGES];                /* +1 when a page's record or its edits change (its cached numbers are redone) */
static struct { uint16_t ver, len, sum, stored; bool ok; } uni_cache[UNI_PAGES];   /* per page: with its edits / as stored */
static uni_cur_t uni_wcur;                          /* the saver's cursor over the page it is writing */
static uint8_t uni_kv[UNI_PAGES][UNI_KNOBS];        /* knob values (RAM: at power-on each knob starts at its start value) */
static uint64_t uni_tog[UNI_PAGES][2];              /* CC toggle pads that are on, per layer (RAM: off at power-on) */
static uint8_t ubtn_tog[UNI_PAGES][2], ubtn_held;    /* v0.49 the mute buttons: toggles on (bit = button), held */
static struct { uint8_t on, cc, ch, num, off; } ubr[4];   /* v0.49 what a held button's release must send */
static uni_latch_t uni_lat[UNI_LATCH_MAX];          /* latched notes: what each latched pad SENT (current page only) */
static uint64_t uni_held;                           /* held pads whose release sends nothing (lit while held) */
static int uni_ed, uni_ed_idx, uni_ed_layer, uni_ed_kpage;   /* on-Fire edit: uni_ed 0 none, 1 a pad, 2 a knob */
static int uni_copy_src = -1;                       /* ALT + a pad held: tapping another pad copies it there */
static int uni_last_knob = -1;                      /* the knob slot turned last (marked on the screen) */
static struct {                                     /* a host page write (10 / 11 / 12) or clear (15) */
    uint8_t state, page, ack;                       /* state 0 idle, 1 receiving chunks, 2 committing; ack = the command to answer */
    bool gen;                                       /* the clear: the payload is the empty page */
    uint16_t len, done, cbase, clen;                /* done = payload bytes in flash; the chunk in RAM covers cbase .. +clen */
    uint32_t last_ms;
    uint8_t chunk[UNI_CHUNK];
} uw;
static char *cat(char *o, const char *str);
static bool compact_all(void);
static void midi_sendn(const uint8_t *m, int n) { if (n > 0 && m && tud_midi_mounted()) (void)tud_midi_stream_write(0, m, (uint32_t)n); }

static void sonicell_effect_type_request(unsigned section)
{
    if(section>=SONICELL_SECTION_COUNT || sonicell_effect_type_valid[section] ||
       sonicell_effect_type_requested[section] || !tud_midi_mounted())return;
    uint8_t request[SONICELL_EFFECT_PARAM_REQUEST_MAX];
    size_t n=sonicell_effect_type_request_build(request,sizeof request,0x10u,section);
    if(n){midi_sendn(request,(int)n);sonicell_effect_type_requested[section]=true;}
}
static void sonicell_effect_param_request_bank(unsigned section)
{
    if(section>=SONICELL_SECTION_COUNT || !tud_midi_mounted())return;
    if(!sonicell_effect_type_valid[section]){sonicell_effect_type_request(section);return;}
    unsigned bank=sonicell_effect_param_banks[section]%SONICELL_EFFECT_PARAM_BANKS;
    for(unsigned k=0;k<4u;k++){
        unsigned parameter=bank*4u+k;
        if(sonicell_effect_param_valid[section][parameter] || sonicell_effect_param_requested[section][parameter])continue;
        uint8_t request[SONICELL_EFFECT_PARAM_REQUEST_MAX];
        size_t n=sonicell_effect_param_request_build(request,sizeof request,0x10u,section,parameter);
        if(n){midi_sendn(request,(int)n);sonicell_effect_param_requested[section][parameter]=true;}
    }
}
static void sonicell_effect_param_invalidate(unsigned section)
{
    if(section>=SONICELL_SECTION_COUNT)return;
    for(unsigned p=0;p<SONICELL_EFFECT_PARAM_COUNT;p++){
        sonicell_effect_param_valid[section][p]=false;
        sonicell_effect_param_requested[section][p]=false;
    }
}
static bool sonicell_effect_type_receive(const uint8_t *message,unsigned length)
{
    unsigned section; uint8_t type;
    if(!sonicell_effect_type_response_parse(message,length,&section,&type))return false;
    /* A different effect type has a different parameter schema. Never reuse
       the previous effect's cached values or let a stale response drive a knob. */
    if (sonicell_effect_type_valid[section] && sonicell_effect_types[section] != type)
        sonicell_effect_param_invalidate(section);
    sonicell_effect_types[section]=type;
    sonicell_effect_type_valid[section]=true;
    sonicell_effect_type_requested[section]=false;
    sonicell_effect_param_request_bank(section);
    dirty = true;
    return true;
}
static void sonicell_effect_param_receive(const uint8_t *message,unsigned length)
{
    unsigned section,parameter; int32_t value;
    if(sonicell_effect_param_response_parse(message,length,&section,&parameter,&value)){
        sonicell_mfx_param_info_t info;
        if (!sonicell_effect_type_valid[section] ||
            !sonicell_mfx_param_label(sonicell_effect_type_get(sonicell_effect_types, section), parameter)[0])
            return; /* Do not attach a response to an effect schema we have not identified. */
        if (sonicell_mfx_param_info(sonicell_effect_type_get(sonicell_effect_types, section), parameter, &info)) {
            bool in_range = true;
            in_range = sonicell_mfx_param_value_valid(&info, value);
            if (!in_range) {
                sonicell_effect_param_valid[section][parameter] = false;
                sonicell_effect_param_requested[section][parameter] = false;
                dirty = true;
                return; /* A native value outside Roland's documented range is not safe to edit. */
            }
        }
        sonicell_effect_params[section][parameter]=(int16_t)value;
        sonicell_effect_param_valid[section][parameter]=true;
        sonicell_effect_param_requested[section][parameter]=false;
        dirty = true;
    }
}


/* the stored page (0 = none, or a version this firmware doesn't know) */
static const uint8_t *uni_base(int page, uint32_t *len)
{
    const uint8_t *r = store2_ptr(KIND_UNI(page), len);
    if (r && uni_len_ok(*len) && r[0] == UNI_VER) return r;
    *len = 0;
    return 0;
}
static int uni_slot(int page, int key)
{
    for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state != US_FREE && uni_ps[i].page == page && uni_ps[i].key == key) return i;
    return -1;
}
static bool uni_has_slots(int page, unsigned mask)
{
    for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state != US_FREE && uni_ps[i].page == page && (mask >> uni_ps[i].state & 1)) return true;
    return false;
}
/* The entry that counts for (page, key): an edit not saved yet, else the stored page, by the index (O(1) for every key,
   SHIFT ones too: the pads repaint every pass). The index follows the page asked for. */
static const uint8_t *uni_entry(int page, int key)
{
    int s = uni_slot(page, key);
    if (s >= 0) return uni_ps[s].del ? 0 : uni_ps[s].e;
    uint32_t len;
    const uint8_t *r = uni_base(page, &len);
    if (!r || key < 0 || key >= UNI_KEYS) return 0;
    if (page != uni_ix_page || r != uni_ix_rec || len != uni_ix_len || uni_gen != uni_ix_gen) {   /* (re)build the index */
        uni_index(r, len, uni_ix);
        uni_ix_page = page; uni_ix_rec = r; uni_ix_len = len; uni_ix_gen = uni_gen;
    }
    return uni_ix[key] == 255 ? 0 : r + UNI_HDR + UNI_ENT * (uint32_t)uni_ix[key];
}
/* a pad's assignment on a layer; a SHIFT press on a pad with no SHIFT assignment plays its base one (*layer = which) */
static bool uni_pad_get(int page, int pad, int *layer, uni_pad_t *p)
{
    const uint8_t *e = *layer ? uni_entry(page, uni_pad_key(pad, UL_SHIFT)) : 0;
    if (!e) { *layer = UL_BASE; e = uni_entry(page, uni_pad_key(pad, UL_BASE)); }
    if (!e) return false;
    *p = uni_pad_of(e);
    return true;
}
static bool uni_knob_get(int page, int slot, uni_knob_t *k)
{
    const uint8_t *e = uni_entry(page, uni_knob_key(slot));
    if (!e) return false;
    *k = uni_knob_of(e);
    return k->type != UK_NONE;
}
/* latched notes off: exactly what each latched pad sent (pad < 0: all of them) */
static void uni_latch_off(int pad)
{
    uint8_t m[3 * UNI_LATCH_MAX];
    int n = uni_latch_release(uni_lat, pad, m, sizeof m);
    if (n) { midi_sendn(m, n); dirty = true; }
}
static void uni_values_reset(int page)              /* knobs to their start values, toggles off (a host rewrote the page) */
{
    for (int s = 0; s < UNI_KNOBS; s++) { uni_knob_t k; uni_kv[page][s] = uni_knob_get(page, s, &k) ? k.init : 64; }
    uni_tog[page][0] = uni_tog[page][1] = 0; ubtn_tog[page][0] = ubtn_tog[page][1] = 0;
}
static void uni_touch(int page) { uni_pver[page]++; dirty = true; }   /* its cached numbers are redone when next asked */
/* a page's length + checksum with its edits, and as stored: one pass (uni_patched_*), only when the page changed */
static void uni_cached(int page)
{
    if (uni_cache[page].ok && uni_cache[page].ver == uni_pver[page]) return;
    uint32_t bl;
    const uint8_t *b = uni_base(page, &bl);
    uni_cache[page].len = (uint16_t)uni_patched_len(b, bl, uni_ps, UNI_SLOTS, page, UNI_ALL);
    uni_cache[page].sum = uni_patched_sum(b, bl, uni_ps, UNI_SLOTS, page, UNI_ALL);
    uni_cache[page].stored = (uint16_t)bl;
    uni_cache[page].ver = uni_pver[page]; uni_cache[page].ok = true;
}
/* bytes a page takes in the budget: the largest of what is stored, what it will be with its edits, and a host write of
   it under way (a Fire edit elsewhere must not take the room that write was promised: review 2026-10-27) */
static uint32_t uni_size(int page)
{
    uni_cached(page);
    uint32_t s = uni_cache[page].stored;
    if (s || uni_has_slots(page, UNI_ALL)) s = uni_cache[page].len > s ? uni_cache[page].len : s;
    if (uw.state && uw.page == page && uw.len > s) s = uw.len;
    return s;
}
static uint32_t uni_used_others(int page) { uint32_t u = 0; for (int p = 0; p < UNI_PAGES; p++) if (p != page) u += uni_size(p); return u; }
static bool uni_dirty(void) { for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state == US_PEND) return true; return false; }
static bool uni_unsaved(void) { for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state != US_FREE) return true; return false; }
static void uni_slots_state(int page, int from, int to)
{
    for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state == from && uni_ps[i].page == page) uni_ps[i].state = (uint8_t)to;
    uni_touch(page);
}
static void save_soon(void);
/* an edit to a page the saver is writing: that write never counts, its edits wait for the next save */
static void uni_save_cancel(int page)
{
    if (saving_kind == KIND_UNI(page) && store2_busy_kind() == KIND_UNI(page)) { store2_cancel(); saving_kind = -1; save_run = false; }
    uni_slots_state(page, US_SAVE, US_PEND);
    if (!save_due) save_soon();
}
/* (page, key) = e, or removed (del), as an edit under way. false = no free slot, or the pages would not fit the budget.
   A pad that changes ends its latched notes first (with what they sent). */
static bool uni_set(int page, int key, const uint8_t *e, bool del)
{
    int s = uni_slot(page, key);
    if (s >= 0 && uni_ps[s].state == US_SAVE) uni_save_cancel(page);
    for (int i = 0; i < UNI_SLOTS && s < 0; i++) if (uni_ps[i].state == US_FREE) s = i;
    if (s < 0) { cat(status_line, "save first"); dirty = true; return false; }   /* 8 edits waiting (AUTOSAVE off): SAVE NOW */
    if (page == G.uni_page && (key < 2 * UNI_PADS || key >= 2 * UNI_BTN_VPAD)) uni_latch_off(key >> 1);   /* (v0.49: buttons too) */
    uni_patch_t old = uni_ps[s];
    uni_ps[s].page = (int8_t)page; uni_ps[s].key = (uint8_t)key; uni_ps[s].del = del; uni_ps[s].state = US_EDIT;
    if (!del) memcpy(uni_ps[s].e, e, UNI_ENT);
    uni_touch(page);
    if (!del && uni_size(page) + uni_used_others(page) > UNI_BUDGET) {
        uni_ps[s] = old;
        uni_touch(page);
        cat(status_line, "pages full"); dirty = true;
        return false;
    }
    return true;
}
/* ALT let go (or the edit left): the edits are done, saved like any edit */
static void uni_edit_end(void)
{
    bool any = false;
    for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state == US_EDIT) { uni_ps[i].state = US_PEND; any = true; }
    if (any) save_soon();
    uni_ed = 0; uni_copy_src = -1; uni_ed_kpage = 0;
    dirty = true;
}
/* v0.49 (public issue 5) THE MUTE BUTTONS IN UNIVERSAL: set up and played like pads (ALT + press = edit it; SHIFT =
   its second assignment); button r is the virtual pad UNI_BTN_VPAD + r (uni.h). Lit green when set up, bright when on. */
static void uni_btn_off(int r)
{
    ubr[r].on = 0;
    midi_send3((uint8_t)((ubr[r].cc ? 0xB0 : 0x80) | ubr[r].ch), ubr[r].num, ubr[r].cc ? ubr[r].off : 0);
}
static void uni_button(int r, bool down)
{
    int vp = UNI_BTN_VPAD + r, pg = G.uni_page, ly = fire_held(UNI_LAYER_BTN) ? UL_SHIFT : UL_BASE;
    dirty = true;
    if (!down) { ubtn_held &= (uint8_t)~(1u << r); return; }
    if (fire_held(UNI_EDIT_BTN)) { uni_ed = 1; uni_ed_idx = vp; uni_ed_layer = ly; uni_ed_kpage = 0; uni_copy_src = -1; }   /* (and it plays) */
    uni_pad_t p; uint8_t m[3];
    if (!uni_pad_get(pg, vp, &ly, &p)) return;
    if (p.type == UT_LATCH) {
        int nl = uni_latch_press(uni_lat, uni_pad_key(vp, ly), p, m);
        if (!nl) cat(status_line, "16 latched");
        midi_sendn(m, nl);
    } else {
        uint8_t tg = (uint8_t)(ubtn_tog[pg][ly] >> r & 1); int n, rel = uni_press(p, &tg, m, &n);
        ubtn_tog[pg][ly] = (uint8_t)((ubtn_tog[pg][ly] & ~(1u << r)) | (unsigned)tg << r);
        midi_sendn(m, n);
        if (rel != UREL_NONE) { ubr[r].on = 1; ubr[r].cc = rel == UREL_CC; ubr[r].ch = p.ch; ubr[r].num = p.num; ubr[r].off = p.off; }
    }
    ubtn_held |= (uint8_t)(1u << r);
}
/* a page's unsaved Fire edits are thrown away (the host replaced the page, or they can no longer fit: USER_GUIDE) */
static void uni_drop_edits(int page, const char *why)
{
    if (page == G.uni_page) { uni_latch_off(-1); uni_ed = 0; uni_copy_src = -1; }
    bool any = false;
    for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state != US_FREE && uni_ps[i].page == page) { uni_ps[i].state = US_FREE; any = true; }
    uni_touch(page);
    if (any) cat(status_line, why);
}

/* host write / clear: the answer F0 7D 'ORC' <cmd> <result> <page> <done hi> <done lo> F7 */
static void uni_ack(int cmd, int res, int page)
{
    if (!tud_midi_mounted()) return;
    const uint8_t m[11] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, (uint8_t)cmd, (uint8_t)res, (uint8_t)(page & 0x7F),
                           (uint8_t)(uw.done >> 7 & 0x7F), (uint8_t)(uw.done & 0x7F), 0xF7};
    tud_midi_stream_write(0, m, sizeof m);
}
static void uw_reader(const void *ctx, uint32_t off, uint8_t *dst, uint32_t n)
{
    (void)ctx;
    for (uint32_t i = 0; i < n; i++, off++)
        dst[i] = uw.gen ? (off < UNI_HDR ? UNI_EMPTY[off] : 0)
                        : (off >= uw.cbase && off < (uint32_t)uw.cbase + uw.clen) ? uw.chunk[off - uw.cbase] : 0xFF;
}
/* claim the space for a page record; no room = compact first (stopped only: it stalls ~1-2 s), else UR_ROOM */
static int uni_begin_write(int page, uint32_t len)
{
    if (store2_begin_src(KIND_UNI(page), len, uw_reader, 0)) return UR_OK;
    if (playing || ext_playing) return UR_ROOM;
    if (compact_all() && store2_begin_src(KIND_UNI(page), len, uw_reader, 0)) return UR_OK;
    return UR_FAIL;
}
/* busy = a commit / clear under way, or the writer is someone else's: answered BUSY with nothing touched (review
   2026-10-27: resetting first let a clear + a begin in one pass commit a 9-byte record of 0xFF) */
static bool uni_host_busy(void) { return uw.state == 2 || (uw.state == 0 && store2_busy()); }
static void uni_host_begin(int page, uint32_t len)  /* 10 */
{
    if (uni_host_busy()) { uni_ack(0x10, UR_BUSY, page); return; }
    if (uw.state == 1) { store2_cancel(); uw.state = 0; }   /* a new begin restarts: the old write never counts */
    uw.done = 0; uw.clen = 0; uw.gen = false;
    int r = uni_begin_check(page, len, uni_used_others(page));
    if (r == UR_OK) r = uni_begin_write(page, len);
    if (r == UR_OK) { uw.state = 1; uw.page = (uint8_t)page; uw.len = (uint16_t)len; uw.cbase = 0; uw.ack = 0x10; uw.last_ms = ms_ticks; }
    uni_ack(0x10, r, page);
}
static void uni_host_chunk(uint32_t off, const uint8_t *d, uint32_t n)   /* 11: answered once the chunk is in flash */
{
    int r = uw.state != 1 ? UR_ORDER : uw.clen ? UR_BUSY : uni_chunk_check(off, n, uw.done, uw.len);
    if (r != UR_OK) { uni_ack(0x11, r, uw.state ? uw.page : 127); return; }
    memcpy(uw.chunk, d, n); uw.cbase = uw.done; uw.clen = (uint16_t)n; uw.ack = 0x11; uw.last_ms = ms_ticks;
}
static void uni_host_commit(uint32_t sum)           /* 12: checked IN FLASH, then the commit word; answered when it counts */
{
    int r = (uw.state != 1 || uw.clen || uw.done != uw.len) ? UR_ORDER : UR_OK;
    if (r == UR_OK) {
        const uint8_t *pl = store2_busy_payload();
        r = !pl ? UR_FAIL : uni_sum(pl, uw.len) != sum ? UR_SUM : uni_check(pl, uw.len);
        if (r != UR_OK) { store2_cancel(); uw.state = 0; }   /* a bad page never counts */
    }
    if (r != UR_OK) { uni_ack(0x12, r, uw.page); return; }
    uw.state = 2; uw.ack = 0x12; uw.last_ms = ms_ticks;
}
static void uni_host_clear(int page)                /* 15: the empty page (9 bytes) */
{
    if (uni_host_busy()) { uni_ack(0x15, UR_BUSY, page); return; }
    if (uw.state == 1) { store2_cancel(); uw.state = 0; }
    uw.done = 0; uw.clen = 0; uw.gen = true;
    int r = uni_begin_write(page, UNI_HDR);
    if (r != UR_OK) { uw.gen = false; uni_ack(0x15, r, page); return; }
    uw.state = 2; uw.page = (uint8_t)page; uw.len = UNI_HDR; uw.done = UNI_HDR; uw.ack = 0x15; uw.last_ms = ms_ticks;
}
/* the main loop: a few flash words per quiet moment (like the saver), never more than the host has sent */
static void uni_poll(bool quiet)
{
    if (!uw.state) return;
    if (!store2_busy()) {                           /* the commit word is in (state 2), or a flash write failed */
        bool ok = uw.state == 2 && !store2_last_failed();
        int p = uw.page;
        uw.state = 0; uw.gen = false;
        if (ok) {                                   /* the host's page replaces any edit made here (USER_GUIDE) */
            uni_drop_edits(p, "edits replaced");
            if (G.uni_page == p) uni_latch_off(-1);
            uni_gen++;
            uni_values_reset(p);
        }
        uni_touch(p);
        uni_ack(uw.ack, ok ? UR_OK : UR_FAIL, p);
        return;
    }
    if (uw.state == 1 && ms_ticks - uw.last_ms > 3000) { store2_cancel(); uw.state = 0; uni_touch(uw.page); return; }   /* the host went quiet */
    if (!quiet) return;
    uint32_t have = uw.clen ? (uint32_t)uw.cbase + uw.clen : uw.done;
    uint32_t target = uw.state == 2 ? store2_words_total() : 8u + (have == uw.len ? (have + 3u) / 4u : have / 4u);
    uint32_t wd = store2_words_done();
    if (wd < target) store2_step(target - wd > 8 ? 8 : target - wd);
    if (uw.state == 1 && uw.clen && store2_busy() && store2_words_done() >= target) {
        uw.done = (uint16_t)(uw.cbase + uw.clen); uw.clen = 0;
        uni_ack(0x11, UR_OK, uw.page);
    }
}

static uint32_t step_us(void) { return 60000000u / (uint32_t)(BPM * 4); }
static uint32_t swing_us(void) { return (uint32_t)((G.swing - 50) * 2) * step_us() / 100; }
static inline int track_pos(int t, uint32_t g) { return (int)(g % (uint32_t)tlen(CURPAT, t)); }
/* Step length and swing delay as they really are: the host's when following external clock. */
static int ext_late(void) { return (G.swing - 50) * 6 / 50; }   /* swung step: this many clock ticks late */
static uint32_t cur_step_us(void) { return (ext_playing && ext_step_len) ? ext_step_len : step_us(); }
static uint32_t cur_swing_us(void) { return (ext_playing && ext_step_len) ? ext_step_len * (uint32_t)ext_late() / 6 : swing_us(); }

/* Song arrangements and their editor/playback state have been retired. Pattern
   launch queues and MUTE-mode chains below remain the sole pattern progression logic. */
/* A step's notes are collected and handed to USB in ONE write, so they leave in one packet.
   (One write per note let the first go out alone and the rest a USB frame later, 2-3 ms.) */
static uint8_t batch[1024];                         /* up to 341 messages: 32 tracks x (lock + 3 notes + their offs + ends) = 30 bytes each */
static uint32_t batch_n;
static void batch_add(uint8_t a, uint8_t b, uint8_t c) { if (batch_n + 3 <= sizeof batch) { batch[batch_n++] = a; batch[batch_n++] = b; batch[batch_n++] = c; } }
static void batch_flush(void) { if (batch_n && tud_midi_mounted()) tud_midi_stream_write(0, batch, batch_n); batch_n = 0; }

static void seq_note_on(uint8_t ch, uint8_t note, uint8_t vel)
{
    for (int i = 0; i < NOFFS; i++)
        if (offs[i].live && offs[i].note == note && offs[i].chan == ch) { batch_add((uint8_t)(0x80 | ch), note, 0); offs[i].live = false; }
    batch_add((uint8_t)(0x90 | ch), note, vel);
}

/* A later sequencer hit cancels this off via seq_note_on. Never retrigger a
   sounding sequencer note, including a tie or slide with no scheduled off. */
static void audition(int t, uint8_t note, uint8_t vel)
{
    if (!audition_on || is_cc(t)) return;
    note = is_mel(t) ? melodic_note(note) : tnote(t);
    uint8_t ch = tchan(t) - 1;
    for (int i = 0; i < PREVIEW; i++)
        if (offs[i].live && offs[i].chan == ch && offs[i].note == note) return;
    for (int i = 0; i < RT_TRACKS; i++) {
        const held_notes_t *h = &held_notes[i];
        if (h->chan == ch)
            for (int j = 0; j < h->n; j++) if (h->note[j] == note) return;
    }
    if (offs[PREVIEW].live) batch_add(0x80 | offs[PREVIEW].chan, offs[PREVIEW].note, 0);
    batch_add(0x90 | ch, note, ctl_trk_vel(vel, trk_level(t)));
    offs[PREVIEW].chan = ch;
    offs[PREVIEW].note = note;
    offs[PREVIEW].at_us = us_now() + 120000;
    offs[PREVIEW].live = true;
    batch_flush();
}
static void rt_audition(int rt, uint8_t note, uint8_t vel)
{
    if (!audition_on || rt_is_cc(rt) || rt < 0 || rt >= RT_TRACKS) return;
    note = rt_track_is_melodic(rt) ? melodic_note(note) : rt_note(rt);
    uint8_t ch = rt_channel(rt) - 1;
    for (int i = 0; i < PREVIEW; i++)
        if (offs[i].live && offs[i].chan == ch && offs[i].note == note) return;
    for (int i = 0; i < RT_TRACKS; i++) {
        const held_notes_t *h = &held_notes[i];
        if (h->chan == ch)
            for (int j = 0; j < h->n; j++) if (h->note[j] == note) return;
    }
    if (offs[PREVIEW].live) batch_add(0x80 | offs[PREVIEW].chan, offs[PREVIEW].note, 0);
    batch_add(0x90 | ch, note, ctl_trk_vel(vel, rt_track_level(rt)));
    offs[PREVIEW].chan = ch;
    offs[PREVIEW].note = note;
    offs[PREVIEW].at_us = us_now() + 120000;
    offs[PREVIEW].live = true;
    batch_flush();
}

static void out_cc(uint8_t ch, uint8_t cc, uint8_t v) { batch_add((uint8_t)(0xB0 | ch), cc, v); }
static void out_off(uint8_t ch, uint8_t n) { batch_add((uint8_t)(0x80 | ch), n, 0); }
static const play_out_t OUT = {out_cc, seq_note_on, out_off};
/* v0.49: a step recorded with quantize off starts later than its step: its note-ons wait in ratq (as ratchet hits do) */
static uint32_t later_at, later_gate; static uint8_t later_tk1;
static void later_on(uint8_t ch, uint8_t note, uint8_t vel)
{
    for (int q = 0; q < NRATQ; q++)
        if (!ratq[q].tk1) { ratq[q].note = note; ratq[q].chan = ch; ratq[q].vel = vel; ratq[q].at_us = later_at; ratq[q].gate_us = later_gate; ratq[q].tk1 = later_tk1; return; }
    seq_note_on(ch, note, vel); add_off(note, ch, later_at + later_gate, later_tk1);   /* (queue full: now, ending on time) */
}
static const play_out_t OUT_LATER = {out_cc, later_on, out_off};

/* MUTE's legacy display index is converted to storage order at each STACK access. */
/* v0.41 CHAINS (MUTE mode, SHIFT + pattern pads): the patterns in the order tapped, each for its length (its longest
   track, in bars), looping back to the first. RAM only. Any other pattern change ends the chain. */
static uint8_t chain[16];
static int chain_n, chain_i, chain_left;            /* entries, the one playing, bars left of it (incl. the coming one) */
static int pat_bars(int p)
{
    int m = PAGE;
    for (int rt = 0; rt < RT_TRACKS; rt++)
        if (rt_tlen(p, rt) > m && steps_track_used(p, rt)) m = rt_tlen(p, rt);
    return (m + PAGE - 1) / PAGE;
}
static void mute_apply(uint32_t g);
static int pattern_for_step(uint32_t g);
static int pattern_fader_slot(int ch, int cc, bool create, int fallback);

/* STACK tracks layer with other tracks; they are not choked on note-on. */
/* Run the whole event at its sounding time, including locks and gate handover. */
static void play_track(int rt, int pattern, uint32_t g, uint32_t gp, uint32_t now, step_t v)
{
    uint32_t span = cur_step_us() - ((g & 1) ? cur_swing_us() : 0);
    int lv = v.b & 3;
    uint8_t ch = (uint8_t)(rt_channel(rt) - 1), notes[4];
    int svel = ctl_step_vel(LEVEL_VEL[lv], v.vel);
    /* CC tracks use the same condition, probability, microtiming and gate
       model as T tracks. The step velocity is the CC value; an explicit lock
       (including value zero) remains an optional override. */
    if (rt_is_cc(rt)) {
        bool fire_lock = rec_skip[rt] != (int32_t)g + 1 &&
            cond_ok(cond_of(v.cond), gp / (uint32_t)rt_tlen(pattern, rt), fire_held(IN_PERFORM)) &&
            (!step_prob(v.b) || rnd() % 100 < PROB_PCT[step_prob(v.b)]);
        if (rec_skip[rt] == (int32_t)g + 1) rec_skip[rt] = 0;
        if (fire_lock) {
            int nr = step_ratchet(v.b);
            uint32_t sub = span / (uint32_t)nr;
            uint32_t gate = sub * (uint32_t)step_gate(v.b) / 100;
            if (v.held && nr == 1) gate = units_us(v.held, cur_step_us());
            uint32_t dly = v.off && !hold_of(v.cond) ? units_us(v.off, cur_step_us()) : 0;
            uint8_t value = v.lock ? (uint8_t)(v.lock - 1) : (uint8_t)svel;
            if (dly) {
                cc_send_pending[rt] = true;
                cc_send_at[rt] = now + dly;
                cc_send_gate[rt] = gate;
                cc_send_value[rt] = value;
                cc_restore_pending[rt] = false;
            } else {
                out_cc(ch, rt_cc_number(rt), value);
                cc_restore_pending[rt] = true;
                cc_restore_at[rt] = now + gate;
            }
        }
        flash_ms[rt] = ms_ticks ? ms_ticks : 1;
        return;
    }
    if (rec_skip[rt] == (int32_t)g + 1) { rec_skip[rt] = 0; return; }
    if (!cond_ok(cond_of(v.cond), gp / (uint32_t)rt_tlen(pattern, rt), fire_held(IN_PERFORM))) return;
    if (step_prob(v.b) && rnd() % 100 >= PROB_PCT[step_prob(v.b)]) return;
    bool melodic = rt_track_is_melodic(rt);
    uint8_t tvel = (uint8_t)ctl_trk_vel(svel, rt_track_level(rt));
    int nr = step_ratchet(v.b);
    uint32_t sub = span / (uint32_t)nr, gate = sub * (uint32_t)step_gate(v.b) / 100;
    if (v.held && nr == 1) gate = units_us(v.held, cur_step_us());
    if (v.cond & STEP_TIMING) v.off = 0;
    uint32_t dly = v.off && !hold_of(v.cond) ? units_us(v.off, cur_step_us()) : 0;
    later_at = now + dly; later_gate = gate; later_tk1 = (uint8_t)(rt + 1);
    int nn = play_step_notes(&v, melodic, melodic ? 0 : rt_note(rt), ch, *rt_track_lock_cc_p(rt), tvel, &held_notes[rt], dly ? &OUT_LATER : &OUT, notes);
    flash_ms[rt] = ms_ticks ? ms_ticks : 1;
    if (!nn) { held_since[rt] = g; return; }
    for (int i = 0; i < nn; i++) {
        if (!dly) add_off(notes[i], ch, now + gate, (uint8_t)(rt + 1));
        for (int k = 1; k < nr; k++)
            for (int q = 0; q < NRATQ; q++)
                if (!ratq[q].tk1) {
                    ratq[q].note = notes[i]; ratq[q].chan = ch; ratq[q].vel = tvel;
                    ratq[q].at_us = now + dly + (uint32_t)k * sub; ratq[q].gate_us = gate; ratq[q].tk1 = (uint8_t)(rt + 1);
                    break;
                }
    }
}

/* At most one late hit from this step and one early hit from the next per track.
   Keep these separate from the ratchet queue so a four-note chord uses one slot. */
typedef struct {
    uint32_t at, gp;
    step_t step;
} timed_hit_t;
static timed_hit_t timed[2][RT_TRACKS];
static uint64_t waiting[2], early_done; static uint32_t timing_grid;
static int early_pattern;

static void timing_add(int early, int t, uint32_t gp, uint32_t at, step_t v)
{
    timed[early][t] = (timed_hit_t){at, gp, v};
    waiting[early] |= UINT64_C(1) << t;
}

static bool rec_held_rt(int rt, int pattern, int pos, uint32_t now);
static void timing_poll(uint32_t now, bool boundary)
{
    /* CC values are held for the programmed gate duration, then return to
       the fader baseline. Polling here gives sub-step gate lengths as well. */
    for (int rt = 0; rt < RT_TRACKS; rt++) {
        int ch = rt_channel(rt);
        if (cc_send_pending[rt] && (int32_t)(now - cc_send_at[rt]) >= 0) {
            out_cc((uint8_t)(ch - 1), rt_cc_number(rt), cc_send_value[rt]);
            cc_send_pending[rt] = false;
            cc_restore_pending[rt] = true;
            cc_restore_at[rt] = now + cc_send_gate[rt];
        }
        if (!cc_restore_pending[rt] || (int32_t)(now - cc_restore_at[rt]) < 0) continue;
        int f = pattern_fader_slot(ch, rt_cc_number(rt), false, 64);
        out_cc((uint8_t)(ch - 1), rt_cc_number(rt), f >= 0 ? fad_val_get(f) : 64);
        cc_restore_pending[rt] = false;
    }
    for (int early = 0; early <= 1; early++) {
        uint32_t g = timing_grid + early;
        for (uint64_t bits = waiting[early]; bits; bits &= bits - 1) {
            int rt = __builtin_ctzll(bits);
            timed_hit_t *hit = &timed[early][rt];
            if (!boundary && (int32_t)(now - hit->at) < 0) continue;
            uint64_t bit = UINT64_C(1) << rt;
            waiting[early] &= ~bit;
            if (early) {
                if (boundary || pattern_for_step(g) != early_pattern || g != hit->gp) continue;
                if (rt_muted_at(rt, early_pattern, g, true)) continue;
                int pos = hit->gp % rt_tlen(early_pattern, rt);
                if (rec_held_rt(rt, early_pattern, pos, now)) continue;
                if (!steps_read(early_pattern, rt, pos, &hit->step) || !(hit->step.cond & STEP_EARLY)) continue;
                if (early_pattern != CURPAT && held_notes[rt].n) play_release(&held_notes[rt], &OUT);
                early_done |= bit;
            }
            play_track(rt, early ? early_pattern : CURPAT, g, hit->gp, now, hit->step);
        }
    }
}

static void play_step(uint32_t g, uint32_t now)
{
    timing_poll(now, true);
    mute_apply(g);
    int was_pat = CURPAT;
    if (g % PAGE == 0 && g > 0 && skip_first_bar_transition) skip_first_bar_transition = false;
    else if (g % PAGE == 0 && queued_pat >= 0) { CURPAT = (uint8_t)queued_pat; queued_pat = -1; touched_global(); }
    else if (g % PAGE == 0 && chain_n) {
        if (chain_left <= 0) { chain_i = (chain_i + 1) % chain_n; CURPAT = chain[chain_i]; chain_left = pat_bars(CURPAT); touched_global(); }
        chain_left--;
    }
    if (CURPAT != was_pat)
        for (int rt = 0; rt < RT_TRACKS; rt++)
            if (held_notes[rt].n && held_since[rt] != g) play_release(&held_notes[rt], &OUT);
    uint64_t skip = early_pattern == CURPAT ? early_done : 0;
    early_done = 0;
    for (int rt = 0; rt < RT_TRACKS; rt++) {
        if (rt_muted_at(rt, CURPAT, g, false)) { if (held_notes[rt].n) play_release(&held_notes[rt], &OUT); continue; }
        if (skip & (UINT64_C(1) << rt)) continue;
        int len = rt_tlen(CURPAT, rt);
        if (held_notes[rt].n && g - held_since[rt] > (uint32_t)len) play_release(&held_notes[rt], &OUT);
        uint32_t gp = g;
        int pos = (int)(gp % (uint32_t)len);
        step_t v;
        if (rec_held_rt(rt, CURPAT, pos, now)) continue;
        if (!steps_read(CURPAT, rt, pos, &v)) continue;
        if (v.cond & STEP_LATE) timing_add(0, rt, gp, now + units_us(v.off, cur_step_us()), v);
        else play_track(rt, CURPAT, g, gp, now, v);
    }
    timing_grid = g;
    early_pattern = pattern_for_step(g + 1);
    uint32_t next = playing ? grid_us : ext_even_at + ((g & 1) ? 2u : 1u) * ext_step_len;
    if (!(g & 1)) next += cur_swing_us();
    if (playing || ext_step_len) {
        for (int rt = 0; rt < RT_TRACKS; rt++) {
            uint32_t gp = g + 1;
            int len = rt_tlen(early_pattern, rt);
            step_t v;
            if (steps_read(early_pattern, rt, (int)(gp % (uint32_t)len), &v) && (v.cond & STEP_EARLY))
                timing_add(1, rt, gp, next - units_us(v.off, cur_step_us()), v);
        }
    }
    batch_flush();
    if (bar_msgs && tud_midi_mounted()) {
        uint8_t bm[CTL_BAR_LEN];
        if (ctl_bar_msg(bm, g, PAGE, CURPAT, CTL_NO_SLOT)) tud_midi_stream_write(0, bm, sizeof bm);
    }
    has_played = true;
    first_step_pending = false;
    dirty = true;
}

static void all_notes_off(void)
{
    waiting[0] = waiting[1] = early_done = 0;
    for (int i = 0; i < NOFFS; i++)
        if (offs[i].live) { batch_add((uint8_t)(0x80 | offs[i].chan), offs[i].note, 0); offs[i].live = false; }
    for (int i = 0; i < NRATQ; i++) ratq[i].tk1 = 0;
    for (int rt = 0; rt < RT_TRACKS; rt++) if (held_notes[rt].n) play_release(&held_notes[rt], &OUT);
    for (int rt = 0; rt < RT_TRACKS; rt++) rec_skip[rt] = 0;
    batch_flush();
}

static void stop(bool rewind)
{
    count_in_active = false;
    if (playing && G.clock_out) midi_send1(0xFC);
    playing = false;
    ext_playing = false;
    all_notes_off();
    pending = -1;
    rec_chord_t = -1;
    for (int i = 0; i < NRECP; i++) if (recp[i].key) rec_finish(i, us_now());   /* v0.49: a note held at STOP ended there */
    if (rewind) { gstep = 0; has_played = false; }
    commit_pending();                               /* live-play changes waiting */
    dirty = true;
}

static void start(uint32_t now)
{
    count_in_active = false;
    if (G.clock_out) midi_send1(gstep == 0 ? 0xFA : 0xFB);
    if (gstep == 0 && play_start_page) {
        gstep = (uint32_t)play_start_page * PAGE;
        skip_first_bar_transition = true;
    }
    first_step_pending = (gstep == 0 || skip_first_bar_transition);
    playing = true;
    step_start_us = now;
    grid_us = now;
    pending = -1;
    rec_chord_t = -1;
    clock_k = 6;
    dirty = true;
}

/* ---------- LEDs ---------- */

/* MUTE ALT + track pad toggles global STACK membership; STACK tracks layer with their column peers. */
static bool in_chain(int p) { for (int k = 0; k < chain_n; k++) if (chain[k] == p) return true; return false; }
static const uint8_t MUTE56_COLUMN_RGB[14][3] = {
    {7,0,0}, {7,3,0}, {7,7,0}, {5,2,7}, {3,7,0}, {0,7,0}, {0,7,4},
    {0,7,7}, {4,0,7}, {7,0,4}, {2,0,7}, {7,0,7}, {0,4,7}, {0,0,7}
};
/* STEP and track-volume rows use the legacy engine order. Resolve each lane
 * through storage order so its colour is identical to its MUTE column. */
static inline const uint8_t *rt_track_rgb(int rt)
{
    if (rt < 0) rt = 0;
    if (rt >= RT_TRACKS) rt = RT_TRACKS - 1;
    return MUTE56_COLUMN_RGB[rt / 4];
}
static void rt_track_length_step(int rt, int dir)
{
    if (rt < 0 || rt >= RT_TRACKS || !dir) return;
    int old = rt_tlen(CURPAT, rt), next;
    if (old % 16) next = dir > 0 ? ((old / 16) + 1) * 16 : (old / 16) * 16;
    else next = old + (dir > 0 ? 16 : -16);
    if (next < 16) next = 16;
    if (next > MAXSTEPS) next = MAXSTEPS;
    if (next == old) return;
    steps_len[CURPAT][rt] = (uint8_t)next;
    edited_pattern(CURPAT);
    dirty = true;
}

static void paint_mute(void)
{
    bool alt = fire_held(IN_ALT) && !fire_held(IN_SHIFT);
    /* Pulse once per quarter-note beat, phase-locked to the running 16th grid. */
    bool blink = (ms_ticks / 400) & 1;
    if (playing) {
        uint32_t beat_us = cur_step_us() * 4u;
        uint32_t beat_pos = (((gstep ? gstep - 1u : 0u) & 3u) * cur_step_us()
                           + (us_now() - step_start_us)) % beat_us;
        blink = beat_pos < beat_us / 2u;
    }
    for (int r = 0; r < VIEW_ROWS; r++)
        for (int c = 0; c < PAGE; c++) {
            int R = 0, Gn = 0, B = 0;
            int display = mute56_track_pad(r, c);
            int p = mute56_pattern_slot(r, c);
            if (display >= 0) {
                int rt = mute56_track_id(display);
                const uint8_t *rgb = MUTE56_COLUMN_RGB[display / 4];
                bool used = steps_track_used(CURPAT, rt);
                bool stacked = stack56_get(G.mgrp, rt);
                bool muted_now = ((G.pat_mute[CURPAT] ^ pend_flip[CURPAT]) >> rt) & 1u;
                bool queued_colour_blink = ((mute_blink_mask[CURPAT] >> rt) & 1u) != 0;
                bool queued_white_blink = ((mute_white_mask[CURPAT] >> rt) & 1u) != 0;
                if (used && queued_white_blink) {
                    /* New exclusive destination and directly queued mutes flash white. */
                    if (blink) R = Gn = B = 7;
                } else if (used && queued_colour_blink) {
                    /* The previously active pad flashes in its own column colour. */
                    if (blink) { R = rgb[0]; Gn = rgb[1]; B = rgb[2]; }
                } else if (alt) {
                    /* STACK view only illuminates populated tracks. STACK members
                       take their own column colour so membership is scannable. */
                    if (used && stacked) {
                        R = (rgb[0] * 3 + 6) / 7;
                        Gn = (rgb[1] * 3 + 6) / 7;
                        B = (rgb[2] * 3 + 6) / 7;
                    } else if (used) R = Gn = B = 1;
                } else if (used) {
                    if (muted_now && !queued_white_blink) R = Gn = B = 1; /* muted but populated: very dim grey */
                    else {
                        int k = (playing || ext_playing) ? (blink ? 7 : 2) : 7;
                        R = (rgb[0] * k + 6) / 7;
                        Gn = (rgb[1] * k + 6) / 7;
                        B = (rgb[2] * k + 6) / 7;
                    }
                }
                if (armed_track == rt) R = Gn = B = 7;
            } else if (p >= 0) {
                p += mute_pat_page * 8;
                if (pat_empty(p)) R = Gn = B = 0;
                else if (p == CURPAT) R = Gn = B = 7;
                else if (p == queued_pat && blink) R = Gn = B = 5;
                else pat_rgb(p, in_chain(p) ? 4 : 1, &R, &Gn, &B);
            }
            led_set(led_pad(r, c, 0), R); led_set(led_pad(r, c, 1), Gn); led_set(led_pad(r, c, 2), B);
        }
    int tm = G.mute_timing % MT_N;
    for (int r = 0; r < VIEW_ROWS; r++) { led_set(LED_ROW_G[r], r != 2 ? 2 : 0); led_set(LED_ROWSIDE_R[r], 0); led_set(LED_ROWSIDE_G[r], 0); }
    led_set(LED_ROWSIDE_G[0], 7);
    led_set(LED_ROWSIDE_R[1], 7);
    led_set(LED_ROWSIDE_G[3], tm == MT_BEAT || tm == MT_PATTERN ? 7 : 0);
    led_set(LED_ROWSIDE_R[3], tm == MT_BAR || tm == MT_PATTERN ? 7 : 0);
}
static const uint8_t MR_GREY[3] = {3, 3, 3};       /* UNIVERSAL's grey (was the MPC remote's, removed in v0.40) */

/* UNIVERSAL: each assigned pad dim in its colour (its base assignment's), bright while held or while a latch / toggle is
   on (SHIFT held: the SHIFT layer's state); the pad being edited blinks white; unassigned pads dark. */
static void paint_uni(void)
{
    int pg = G.uni_page, want = fire_held(UNI_LAYER_BTN) ? UL_SHIFT : UL_BASE;
    bool blink = (ms_ticks / 200) & 1;
    for (int pad = 0; pad < 64; pad++) {
        int r = pad / 16, c = pad % 16, R = 0, Gn = 0, B = 0, ly = want;
        uni_pad_t p;
        if (uni_pad_get(pg, pad, &ly, &p)) {
            const uint8_t *be = uni_entry(pg, uni_pad_key(pad, UL_BASE));
            int col = be ? uni_pad_of(be).col : UNI_COL_GREY;
            const uint8_t *rgb = col < 16 ? FAD_RGB[col] : MR_GREY;
            bool on = live[pad].on || (uni_held >> pad & 1) || (p.type == UT_LATCH && uni_latch_on(uni_lat, uni_pad_key(pad, ly)))
                      || (p.type == UT_TOGGLE && (uni_tog[pg][ly] >> pad & 1));
            int k = on ? 7 : 2;
            R = (rgb[0] * k + 6) / 7; Gn = (rgb[1] * k + 6) / 7; B = (rgb[2] * k + 6) / 7;
        }
        if (uni_ed == 1 && uni_ed_idx == pad && blink) R = Gn = B = 7;
        led_set(led_pad(r, c, 0), R); led_set(led_pad(r, c, 1), Gn); led_set(led_pad(r, c, 2), B);
    }
    for (int r = 0; r < VIEW_ROWS; r++) {           /* v0.49 the mute buttons: set up = dim, on = bright, being edited = blinks */
        int vp = UNI_BTN_VPAD + r, ly = want, k = 0;
        uni_pad_t p;
        if (uni_pad_get(pg, vp, &ly, &p))
            k = ubr[r].on || (ubtn_held >> r & 1) || (p.type == UT_LATCH && uni_latch_on(uni_lat, uni_pad_key(vp, ly)))
                || (p.type == UT_TOGGLE && (ubtn_tog[pg][ly] >> r & 1)) ? 7 : 1;
        if (uni_ed == 1 && uni_ed_idx == vp) k = blink ? 7 : 0;
        led_set(LED_ROW_G[r], k); led_set(LED_ROWSIDE_R[r], 0); led_set(LED_ROWSIDE_G[r], 0);
    }
}

/* FADERS: each row a fader in its colour, lit up to its level, dim beyond. The row after the last
   fader (if there's room) shows a dim mark: its row button adds a fader. */
/* beat / bar mark colours: which channels light (at level 1, or 2 for "both"'s bar mark) */
#define MARK_N 7
static const uint8_t MARK_RGB[MARK_N][3] = {{0, 0, 1}, {1, 1, 1}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 1}, {0, 1, 1}};
static const char *const NM_MARKCOL[MARK_N] = {"blue", "white", "red", "green", "yellow", "purple", "cyan"};

static void paint_faders(void)
{
    fset_t s = fset();
    for (int r = 0; r < VIEW_ROWS; r++) {
        int f = *s.top + r;
        bool add = f == s.n;
        for (int c = 0; c < PAGE; c++) {
            int R = 0, Gn = 0, B = 0;
            if (f < s.n) {
                const uint8_t *rgb = FAD_RGB[fad_col_get(f) & 15];
                int pst = ctl_fader_pad(c, fad_val_get(f));           /* bright up to the level's tip pad, the tip dim, dark above */
                if (pst == 2) { R = rgb[0]; Gn = rgb[1]; B = rgb[2]; }
                else if (pst == 1) { R = rgb[0] ? 1 : 0; Gn = rgb[1] ? 1 : 0; B = rgb[2] ? 1 : 0; }
            } else if (add && c == 0) R = Gn = B = 1;   /* "+": add a fader here */
            led_set(led_pad(r, c, 0), R);
            led_set(led_pad(r, c, 1), Gn);
            led_set(led_pad(r, c, 2), B);
        }
        led_set(LED_ROW_G[r], held_row == r ? 7 : (f < s.n ? 3 : add ? 1 : 0));
        led_set(LED_ROWSIDE_R[r], 0); led_set(LED_ROWSIDE_G[r], 0);
    }
}

/* STEP pressed again (v0.23): one volume fader per track, 4 rows at a time. Each row is lit up to the track's level in the
   track's own colour; the row buttons still mute (same lights as the step view). */
static void paint_trkvol(void)
{
    for (int r = 0; r < VIEW_ROWS; r++) {
        int t = step_view_track(r);
        const uint8_t *rgb = rt_track_rgb(t);
        int tl = rt_track_level(t);
        for (int c = 0; c < PAGE; c++) {
            int R, Gn, B, pst = ctl_fader_pad(c, tl);       /* bright up to the level's tip pad, the tip dim, dark above */
            if (pst == 2) { R = rgb[0]; Gn = rgb[1]; B = rgb[2]; }
            else if (pst == 1) { R = rgb[0] ? 1 : 0; Gn = rgb[1] ? 1 : 0; B = rgb[2] ? 1 : 0; }
            else { R = Gn = B = 0; }
            if (step_view_muted(t)) { R = R ? 1 : 0; Gn = Gn ? 1 : 0; B = B ? 1 : 0; }
            led_set(led_pad(r, c, 0), R);
            led_set(led_pad(r, c, 1), Gn);
            led_set(led_pad(r, c, 2), B);
        }
        led_set(LED_ROW_G[r], held_row == r ? 7 : (step_view_muted(t) ? 0 : 3));
        led_set(LED_ROWSIDE_R[r], step_view_muted(t) ? 7 : 0);
        led_set(LED_ROWSIDE_G[r], 0);
    }
}

/* Hold PATTERN: patterns 1-16 on the top row, 17-32 on the second. Bright = current, blinking = queued. */
static void paint_picker(void)
{
    int cur = CURPAT;
    bool blink = (ms_ticks / 150) & 1;
    for (int r = 0; r < VIEW_ROWS; r++)
        for (int c = 0; c < PAGE; c++) {
            int R = 0, Gn = 0, B = 0;
            if (r < 2) {
                int p = r * 16 + c;
                int k = p == cur ? 7 : p == queued_pat ? (blink ? 7 : 2) : 2;
                pat_rgb(p, k, &R, &Gn, &B);
            }
            led_set(led_pad(r, c, 0), R);
            led_set(led_pad(r, c, 1), Gn);
            led_set(led_pad(r, c, 2), B);
        }
    for (int r = 0; r < VIEW_ROWS; r++) { led_set(LED_ROW_G[r], 0); led_set(LED_ROWSIDE_R[r], 0); led_set(LED_ROWSIDE_G[r], 0); }
}

/* DRUM routing matrix: columns are Parts 1-16; rows are L/R, MFX1, MFX2, MFX3. */
static void paint_drum(void)
{
    /* Physical rows top-to-bottom: L/R white, MFX3 blue, MFX2 green, MFX1 red. */
    static const uint8_t route_rgb[SONICELL_ROUTE_COUNT][3] = {
        {7, 0, 0}, {0, 7, 0}, {0, 0, 7}, {7, 7, 7}
    };
    for (int part = 0; part < SONICELL_PART_COUNT; ++part) {
        int selected = sonicell_part_route_get(G.sonicell_part_route, (unsigned)part);
        for (int route = 0; route < SONICELL_ROUTE_COUNT; ++route) {
            int k = route == selected ? 7 : 0;
            const uint8_t *rgb = route_rgb[route];
            int physical_row = route == SONICELL_ROUTE_LR ? 0 : 4 - route;
            led_set(led_pad(physical_row, part, 0), (rgb[0] * k + 6) / 7);
            led_set(led_pad(physical_row, part, 1), (rgb[1] * k + 6) / 7);
            led_set(led_pad(physical_row, part, 2), (rgb[2] * k + 6) / 7);
        }
    }
    for (int r = 0; r < VIEW_ROWS; ++r) {
        bool selected_section = sonicell_section_get(sonicell_selected_section) == (sonicell_section_t)r;
        /* Light the physical MUTE/SOLO side button itself as well as its adjacent indicator. */
        led_set(LED_ROW_G[r], selected_section ? 7 : 0);
        led_set(LED_ROWSIDE_R[r], 0);
        led_set(LED_ROWSIDE_G[r], selected_section ? 7 : 0);
    }
}

static void __attribute__((noinline)) paint(void)
{
    bool run = playing || ext_playing;
    if (picker_on()) paint_picker();
     else if (fader_mode()) paint_faders();
    else if (mode == MODE_UNI) paint_uni();
    else if (mode == MODE_MUTE) paint_mute();
    else if (mode == MODE_DRUM) paint_drum();
     else if (trkvol) paint_trkvol();
    else {
    uint32_t last = gstep ? gstep - 1 : 0;
    bool arm_blink = (ms_ticks / 200) & 1;
    for (int r = 0; r < VIEW_ROWS; r++) {
        int t = step_view_track(r);
        int len = step_view_len(CURPAT, t), head = step_view_pos(t, last);
        const uint8_t *rgb = rt_track_rgb(t);
        for (int c = 0; c < PAGE; c++) {
            int s = page * PAGE + c, R = 0, Gn = 0, B = 0;
            if (s < len) {
                int lv = steps_get(CURPAT, t, s) & 3;
                bool is_head = has_played && run && s == head;
                if (lv != LV_OFF) {
                    step_t sv; steps_read(CURPAT, t, s, &sv);
                    int k = sv.vel ? ctl_vel_bright(sv.vel) : LEVEL_BRIGHT[lv];   /* v0.40: a step's own velocity shows in its brightness */
                    uint8_t sb = sv.b;
                    bool special = step_prob(sb) || step_ratchet(sb) > 1 || (sb >> 6) || sv.cond || sv.lock || sv.ch2 || sv.ch3 || sv.ch4;
                    if (special && ((ms_ticks / 300) & 1)) k = k > 2 ? k - 2 : 1;   /* gentle pulse: the step has settings */
                    R = (rgb[0] * k + 6) / 7; Gn = (rgb[1] * k + 6) / 7; B = (rgb[2] * k + 6) / 7;
                    if (step_view_muted(t)) R = Gn = B = 1; /* muted MIDI steps are neutral dim grey, not dimmed track colour */
                    if (is_head && !step_view_muted(t)) R = Gn = B = 7;
                } else {
                    /* T1-T32 explicit gate length: show the occupied span as dim continuation cells.
                       The trigger step keeps its velocity colour; following empty cells use a clearly visible dim level. */
                    bool gate_tail = false;
                    if (!rt_track_is_melodic(t)) {
                        for (int back = 1; back < ST_MAXSTEPS && back <= s; back++) {
                            step_t gv;
                            if (!steps_read(CURPAT, t, s - back, &gv)) continue;
                            int span = gv.held ? (gv.held + 127) / 128 : 1;
                            if (span > back) { gate_tail = true; break; }
                        }
                    }
                    if (gate_tail) {
                        if (step_view_muted(t)) R = Gn = B = 1;
                        else { R = rgb[0] ? 1 : 0; Gn = rgb[1] ? 1 : 0; B = rgb[2] ? 1 : 0; }
                    } else if (is_head) {
                        R = Gn = B = 2;
                    } else if (!G.mark_off && (G.mark_space == 1 ? s % 16 == 0 : s % 4 == 0)) {
                    /* beat / bar marks (BROWSER > Display): level 1 = the LED driver's lowest; dim blue by default (white =
                       3 channels at level 1 was too bright, the owner 2026-10-14). "both": the bar mark at level 2. */
                    const uint8_t *mc = MARK_RGB[G.mark_col % MARK_N];
                    int ml = (G.mark_space == 2 && s % 16 == 0) ? 2 : 1;
                    R = mc[0] * ml; Gn = mc[1] * ml; B = mc[2] * ml;
                    }
                }
            }
            led_set(led_pad(r, c, 0), R);
            led_set(led_pad(r, c, 1), Gn);
            led_set(led_pad(r, c, 2), B);
        }
        led_set(LED_ROW_G[r], armed_track == t ? (arm_blink ? 7 : 1) : held_row == r ? 7 : (step_view_muted(t) ? 0 : 3));
        led_set(LED_ROWSIDE_R[r], step_view_muted(t) ? 7 : 0);
        led_set(LED_ROWSIDE_G[r], armed_track == t ? (arm_blink ? 7 : 1) : 0);
    }
    }
    led_set(LED_PATSONG_G, 0);                       /* retired Song-mode indicator */
    led_set(LED_PATSONG_Y, mode == MODE_MUTE ? 7 : 0);
    led_set(LED_SHIFT_Y, fire_held(IN_SHIFT) ? 7 : 1);
    led_set(LED_ALT_Y, fire_held(IN_ALT) ? 7 : row_clear_ok() ? (((ms_ticks / 300) & 1) ? 7 : 1) : 1);   /* v0.40f: blinks = ALT clears the held row */
    /* The four lights beside KNOB MODE (CHANNEL / MIXER / USER 1 / USER 2): only the selected one is lit. The other three
       were at level 1 until v0.34c and the owner could hardly tell which was on (2026-11-12: "the mode lights are blaring
       constantly so hard you almost can't tell which you're on ... the corner ones"; even 1 of 21 steps was "still too
       bright"). ORC mode and Akai's firmware light one of them too. */
    if (held_t >= 0 && held_row < 0) {             /* a step held: which page its knobs are on (CHANNEL = 1, MIXER = 2) */
        led_set(LED_CHANNEL, knob_page == 0 ? 5 : 0); led_set(LED_MIXER, knob_page == 1 ? 5 : 0);
        led_set(LED_USER1, 0); led_set(LED_USER2, 0);
    } else if (mode == MODE_UNI && uni_ed == 1) {  /* editing a pad: which knob page (CHANNEL = 1, MIXER = 2) */
        led_set(LED_CHANNEL, uni_ed_kpage == 0 ? 5 : 0); led_set(LED_MIXER, uni_ed_kpage == 1 ? 5 : 0);
        led_set(LED_USER1, 0); led_set(LED_USER2, 0);
    } else {                                        /* otherwise: the free-knob bank, 1-4 (UNIVERSAL: its own) */
        int kb = (mode == MODE_DRUM ? sonicell_effect_param_banks[sonicell_section_get(sonicell_selected_section)] : (mode == MODE_UNI ? G.uni_bank : *kc_bank(kctx()))) & 3;
        led_set(LED_CHANNEL, kb == 0 ? 5 : 0); led_set(LED_MIXER, kb == 1 ? 5 : 0);
        led_set(LED_USER1, kb == 2 ? 5 : 0); led_set(LED_USER2, kb == 3 ? 5 : 0);
    }
    led_set(LED_PERFORM_R, fire_held(IN_PERFORM) ? 7 : 0);  /* FILL while held */
    led_set(LED_BROWSER, menu_on ? 7 : 1);   /* the menu button: lit while the menu is open */
    /* v0.49b: each light is written ONCE per paint. TIM4 shows led_level as it is at any moment, so a light set to one
       value and then overwritten later in the same paint flickers on every repaint (the owner 2026-12-12: GRID < > while
       hitting DRUM pads; NOTE / DRUM while scrolling faders). */
    {
        led_set(LED_PLAY_G, run ? 7 : 0);
        led_set(LED_PLAY_Y, run ? 0 : 2);
        led_set(LED_STOP_Y, run ? 2 : 0);
        led_set(LED_STEP_Y, accent_on ? (((ms_ticks / 150) & 1) ? 7 : 0)   /* v0.45: accent mode = a fast blink, in every mode */
                          : mode == MODE_STEP ? (trkvol && ((ms_ticks / 300) & 1) ? 2 : 7) : 1);   /* blinks while the track faders are up */
        led_set(LED_NOTE_Y, mode == MODE_STEP && audition_on ? 4 : 1);
        led_set(LED_DRUM_Y, mode == MODE_DRUM ? 7 : 1);
        led_set(LED_REC_Y, rec_arm ? 7 : 0);
        led_set(LED_PERFORM_Y, mode == MODE_FADER ? 7 : mode == MODE_UNI ? (((ms_ticks / 300) & 1) ? 7 : 2) : 1);
        if (mode == MODE_UNI) {                 /* GRID = page 1-8 */
            led_set(LED_GRID_L, G.uni_page > 0 ? 2 : 0);
            led_set(LED_GRID_R, G.uni_page < UNI_PAGES - 1 ? 2 : 0);
        } else if (mode == MODE_MUTE && held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks)) {
            led_set(LED_GRID_L, rt_tlen(CURPAT, held_mute_track) > 16 ? 5 : 1);
            led_set(LED_GRID_R, rt_tlen(CURPAT, held_mute_track) < MAXSTEPS ? 5 : 1);
        } else if (mode == MODE_DRUM) {
            led_set(LED_GRID_L, 0); led_set(LED_GRID_R, 0);
        } else if (mode == MODE_MUTE) {
            int last_bar = pat_bars(CURPAT) - 1;
            if (last_bar < 0) last_bar = 0;
            bool bank_layer = fire_held(IN_ALT) && !fire_held(IN_SHIFT);
            led_set(LED_GRID_L, bank_layer ? (mute_pat_page > 0 ? 5 : 0) : (play_start_page > 0 ? 5 : 0));
            led_set(LED_GRID_R, bank_layer ? (mute_pat_page < 3 ? 5 : 0) : (play_start_page < last_bar ? 5 : 0));
        } else {
            led_set(LED_GRID_L, mode == MODE_STEP && page > 0 ? 2 : 0);
            led_set(LED_GRID_R, mode == MODE_STEP && page < PAGES - 1 ? 2 : 0);
        }
        bool blink = (ms_ticks / 150) & 1;
        led_set(LED_PAT_UP, queued_pat >= 0 && queued_pat > CURPAT ? (blink ? 7 : 0) : 1);
        led_set(LED_PAT_DN, queued_pat >= 0 && queued_pat < CURPAT ? (blink ? 7 : 0) : 1);
    }
}

/* ---------- screen ---------- */

static void fmt_int(char *o, int v) { char t[12]; int n = 0; if (v < 0) { *o++ = '-'; v = -v; } do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *o++ = t[--n]; *o = 0; }
static char *cat(char *o, const char *str) { while (*str) *o++ = *str++; *o = 0; return o; }
static char *cat_int(char *o, int v) { fmt_int(o, v); return o + strlen(o); }

/* ---------- the PI VU bars + the BROWSER menu ----------
   PI VU: the pads show the Pi's audio as 16 bars instead of the steps. They start by hand (menu: Start Pi VU) or when
   the host asks (02 01); nothing starts them by itself. The first touch of any pad, button or knob only ends them (it is
   not also an edit); SHIFT, ALT, PLAY, STOP and BROWSER (the menu) work as usual. Started by hand, they wait through a
   quiet Pi (the bars fall to dark, then come back with the levels); started by the host, its silence ends them.
   v0.31r: the light SHOWS that used to live here are gone (lights.h).
   A frame is drawn 2 columns at a time, only when the next step is not about to be due (the rule a
   flash write follows), and committed to the LEDs when all 16 columns are done. */

static void saver_start(void);                      /* (save / load section, below) */
static bool save_aux_only;                      /* auxiliary crash-only save when autosave is off */
/* The menu. Items edit G fields directly; SELECT scrolls, pushing it opens / confirms, BROWSER backs out. */
/* Free-knob banks (v0.20): with nothing held, KNOB MODE steps banks 1-4 and the knobs do what the bank says. Bank 1 out
   of the box = the old behaviour (knob 1 swing, knobs 2-4 relative CC 17 / 18 / 19 on ch 1); banks 2-4 = CC 20-31. */
#define KB_SWING 128
#define KB_TEMPO 129
#define KB_PADVEL 130                               /* v0.42: the live pads' velocity */
static void kb_fn_name(char *o, int f);
static void kb_fn_step(int c, int b, int k, int d, int big);
/* v0.29: each SECTION has its own 4 banks: STEP, NOTE, DRUM, the MPC remote (kctx: the one the pads are in now). */
enum { KC_STEP, KC_NOTE, KC_MPC, KC_PATTERN, KC_N };
static const char *const NM_KCTX[KC_N] = {"step", "note", "remote", "Pattern"};
/* KC_MPC retains the former remote bank's saved slot; it is not a live performance mode. */
static int kctx(void) { return mode == MODE_MUTE ? KC_PATTERN : KC_STEP; }
static uint8_t *kc_bank(int c) { return c > 0 && c < KC_N ? &G.kbx_bank[c - 1] : &G.knob_bank; }
static uint8_t *kc_fn(int c, int b, int k) { return c > 0 && c < KC_N ? &G.kbx_fn[c - 1][b & 3][k & 3] : &G.kb_fn[b & 3][k & 3]; }
static uint8_t *kc_ch(int c, int b, int k) { return c > 0 && c < KC_N ? &G.kbx_ch[c - 1][b & 3][k & 3] : &G.kb_ch[b & 3][k & 3]; }
static uint8_t *kc_abs(int c, int b, int k) { return c > 0 && c < KC_N ? &G.kbx_abs[c - 1][b & 3][k & 3] : &G.kb_abs[b & 3][k & 3]; }
static uint8_t kb_val[KC_N][4][4];                  /* absolute knobs' values (64 at boot: main) */

static int kb_fn(int c, int b, int k)
{
    int f = *kc_fn(c, b, k);
    if (f >= 1 && f <= KB_PADVEL) return f;
    if ((b & 3) == 0) return (k & 3) == 0 ? KB_SWING : 16 + (k & 3);
    return 16 + 4 * (b & 3) + (k & 3);
}
static int kb_chan(int c, int b, int k) { int ch = *kc_ch(c, b, k); return ch >= 1 && ch <= 16 ? ch : 1; }
/* v0.29, once: NOTE / DRUM / MPC start as copies of the STEP banks (so nothing changes until one is edited) */
static void kc_init_copies(void)
{
    if (!G.kbx_init) {
        for (int c = 0; c < KC_N - 1; c++) {
            G.kbx_bank[c] = G.knob_bank;
            memcpy(G.kbx_fn[c], G.kb_fn, sizeof G.kb_fn); memcpy(G.kbx_ch[c], G.kb_ch, sizeof G.kb_ch); memcpy(G.kbx_abs[c], G.kb_abs, sizeof G.kb_abs);
        }
        G.kbx_init = 1;
    }
    if (!G.pat_knob_init) {
        static const uint8_t pc[2][4] = {{74,71,73,72},{75,91,93,7}};
        G.kbx_bank[KC_PATTERN - 1] = 0;
        G.kbx_init = 1;
        for (int b = 0; b < 2; b++) for (int k = 0; k < 4; k++) {
            G.kbx_fn[KC_PATTERN - 1][b][k] = pc[b][k];
            G.kbx_ch[KC_PATTERN - 1][b][k] = 0;
            G.kbx_abs[KC_PATTERN - 1][b][k] = 1;
        }
        G.pat_knob_banks = 2; G.pat_knob_init = 1; edited_global();
    }
}

/* MIDI clock out on / off: SHIFT + PLAY and BROWSER > Playing (a running clock gets a STOP / CONTINUE so gear follows) */
static void clock_out_toggle(void)
{
    if (playing && G.clock_out) midi_send1(0xFC);
    G.clock_out = !G.clock_out;
    if (playing && G.clock_out) midi_send1(0xFB);
    cat(status_line, G.clock_out ? "clk out" : "clk off");
    dirty = true; touched_global();
}

enum { MK_ENUM, MK_ACT, MK_SUB,
       MK_INFO,                                     /* a read-only line (the shortcut pages): the name is the whole text */
       MK_TEMPO, MK_SWING, MK_CLOCK,                /* Playing: the same values SHIFT + SELECT, knob 1, SHIFT + PLAY change */
       MK_PADVEL,                                   /* v0.42 Playing: the live pads' velocity */
       MK_KSEC, MK_KBANK, MK_KSEL, MK_KFN, MK_KCH, MK_KMODE, MK_KBANKS, /* Knobs: section, bank, knob, function, channel, mode, active banks */
       MK_ROOM,                                         /* Memory (v0.26): read-only, n = 0 drum steps left, 1 note steps left, 2 % used */
       MK_ROOT, MK_ABOUT };                             /* About (v0.35): read-only, n = ABOUT_* (crash.h crash_about_value) */
/* grp = the menu page the item is on (0 = the top); a MK_SUB item opens page n. */
/* MK_ENUM and MK_ACT never need both pointers. Keep each row at 16 bytes on the Fire. */
typedef struct {
    const char *name;
    uint8_t grp, kind, n;
    uint8_t *v;
    union { const char *const *names; void (*act)(void); };
} mitem_t;

static crash_info_t crash_boot;                     /* (defined with the crash code below; the About page reads it) */
static void menu_save_now(void);
static void set_mode(int m);
static int menu_knob;                               /* Knobs page: the knob being set up (0-3) */
static int menu_kc;                                 /* Knobs page: the section being set up (the one the pads were in when the menu opened) */
static const char *const NM_AUTOSAVE[2] = {"on", "off"};   /* autosave_off = 0 means ON */
static const char *const NM_MARKS[2] = {"on", "off"};   /* mark_off 0 = marks on */
static const char *const NM_SPACING[3] = {"every beat", "every bar", "beat+bar"};
static const char *const NM_KMODE[2] = {"relative", "absolute"};
static const char *const NM_KBANKS[4] = {"1", "2", "3", "4"};
static const char *const NM_QUANT[2] = {"on", "off"};   /* v0.49: rec_loose 0 = quantize on */
static const char *const NM_MIDI_IN[17] = {"16","1","2","3","4","5","6","7","8","9","10","11","12","13","14","15","16"};
static const char *const NM_PADHOLD[6] = {"off", "10 ms", "20 ms", "30 ms", "40 ms", "60 ms"};   /* = PAD_HOLD_MS */
static uint8_t map_root;                            /* temporary, zero-based menu index for MIDI notes 1..127 */
static void map_chromatic(void);
static void map_major(void);
static const mitem_t MENU[] = {
    /* the top page */
    {"Quantize",    0, MK_ENUM,   2, &G.rec_loose, .names = NM_QUANT},
    {"MIDI In ch",   0, MK_ENUM,  17, &G.midi_in_ch, .names = NM_MIDI_IN},   /* v0.49: REC lands notes on the step, or as played (first: the owner) */
    {"Autosave",    0, MK_ENUM,   2, &G.autosave_off, .names = NM_AUTOSAVE},
    {"Save now",    0, MK_ACT,    0, 0, .act = menu_save_now},
    {"Playing",     0, MK_SUB,    2, 0, {0}},
    {"Note Map",    0, MK_SUB,    1, 0, {0}},
    {"Knobs",       0, MK_SUB,    3, 0, {0}},
    {"Display",     0, MK_SUB,    4, 0, {0}},
    {"Memory",      0, MK_SUB,    16, 0, {0}},
    {"Shortcuts",   0, MK_SUB,    5, 0, {0}},
    {"About",       0, MK_SUB,    17, 0, {0}},     /* v0.35: version + the crash on record, for a tester's photo */
    /* page 1: track note mapping */
    {"Root Note",   1, MK_ROOT,   127, &map_root, {0}},
    {"Map Chromatic", 1, MK_ACT,  0, 0, .act = map_chromatic},
    {"Map Major",   1, MK_ACT,    0, 0, .act = map_major},
    /* page 2: playing (the shortcuts still work) */
    {"Tempo",       2, MK_TEMPO,  0, 0, {0}},
    {"Swing",       2, MK_SWING,  0, 0, {0}},
    {"Clock out",   2, MK_CLOCK,  0, 0, {0}},
    {"Pad release", 2, MK_ENUM,   6, &G.pad_hold, .names = NM_PADHOLD},
    {"Pad velocity", 2, MK_PADVEL, 0, 0, {0}},   /* v0.42 */
    /* page 3: knobs (the free knobs, nothing held; KNOB MODE steps the bank) */
    {"Section",     3, MK_KSEC,   0, 0, {0}},
    {"Bank",        3, MK_KBANK,  0, 0, {0}},
    {"Knob",        3, MK_KSEL,   0, 0, {0}},
    {"Sends",       3, MK_KFN,    0, 0, {0}},
    {"Channel",     3, MK_KCH,    0, 0, {0}},
    {"Mode",        3, MK_KMODE,  0, 0, {0}},
    {"Active banks",3, MK_KBANKS, 0, 0, {0}},
    /* page 4: display */
    {"Beat marks",  4, MK_ENUM,   2, &G.mark_off, .names = NM_MARKS},
    {"Colour",      4, MK_ENUM,   MARK_N, &G.mark_col, .names = NM_MARKCOL},
    {"Spacing",     4, MK_ENUM,   3, &G.mark_space, .names = NM_SPACING},
    /* page 5: shortcuts (each a page of read-only lines, <= 19 characters: the screen's width beside the scroll bar) */
    {"Steps",       5, MK_SUB,    6, 0, {0}},
    {"Hold a step", 5, MK_SUB,    7, 0, {0}},
    {"Hold a mute btn", 5, MK_SUB, 8, 0, {0}},
    {"Patterns",    5, MK_SUB,    9, 0, {0}},
    {"PAT/SONG", 5, MK_SUB,       10, 0, {0}},   /* v0.45: the launcher + the song editor */
    {"Playing",     5, MK_SUB,    11, 0, {0}},
    {"Note mode",   5, MK_SUB,    12, 0, {0}},
    {"Drum mode",   5, MK_SUB,    13, 0, {0}},
    {"Faders",      5, MK_SUB,    14, 0, {0}},
    {"Knobs",       5, MK_SUB,    15, 0, {0}},
    /* (the shortcut lines themselves: help_pages below) */
    /* page 16: memory (v0.26): how much room the steps have left (read-only) */
    {"Drum steps left", 16, MK_ROOM, 0, 0, {0}}, {"Note steps left", 16, MK_ROOM, 1, 0, {0}},
    {"Memory used", 16, MK_ROOM, 2, 0, {0}},
    /* page 17: about (v0.35): which firmware, and the crash on record (read-only; a photo of it is a bug report) */
    /* v0.35b: the first screenful (6 rows) holds everything a crash needs (build + PC + LR = where in the code), so ONE photo
       is enough; the counts come after */
    {"Version",  17, MK_ABOUT, ABOUT_VERSION, 0, {0}}, {"Build",    17, MK_ABOUT, ABOUT_BUILD, 0, {0}},
    {"Crash",    17, MK_ABOUT, ABOUT_CAUSE, 0, {0}},   {"In",       17, MK_ABOUT, ABOUT_STAGE, 0, {0}},
    {"PC",       17, MK_ABOUT, ABOUT_PC, 0, {0}},      {"LR",       17, MK_ABOUT, ABOUT_LR, 0, {0}},
    {"Crashes",  17, MK_ABOUT, ABOUT_TOTAL, 0, {0}},   {"Uptime",   17, MK_ABOUT, ABOUT_UPTIME, 0, {0}},
    {"Misreads", 17, MK_ABOUT, ABOUT_MISREADS, 0, {0}},
};
/* Each shortcut page is a list of NUL-terminated rows. The compiler adds
   the final empty row. This saves a pointer and page number per line. */
static const char *const help_pages[] = {
    /* page 6 */
    "Press: step on/off\0" "SH+pad: vel level\0" "ALT+pad: length\0"
    "GRID: step page\0" "SELECT: scroll rows\0" "Push SEL: audition\0"
    "SH+PAT: 4 rows\0" "STEP+SEL: 4 rows\0" "STEP+push SEL: jump\0"
    "KNOB MODE: bank +\0" "  its tracks too\0" "Mute button: mute\0"
    "Tap PERFORM: faders\0" "Hold PERFORM: fills\0",
    /* page 7 */
    "SELECT: velocity\0" "  ALT+SELECT: x10\0" "Hold several: all\0"
    "KNOB MODE: 1 <-> 2\0" "1A: ratchet\0" "1B: chance\0"
    "1C: note\0" "1D +/-64 SHIFT x8\0" "2A: condition\0"
    "  fill=hold PERFORM\0" "2B: lock value\0" "2C: chord\0"
    "2D: gate 25-95%\0" "  then tie, slide\0",
    /* page 8 */
    "1A: track channel\0" "1B: track note\0" "1C: lock CC\0"
    "M row 1B: new note\0" "SH+1D: note / CC\0" "ALT: clear steps\0"
    "SELECT: track vol\0" "1D: shift steps\0",
    /* page 9 */
    "PAT: next/previous\0" "Hold PAT: picker\0" "PAT+1A: color\0"
    "ALT+PAT: copy\0",
    /* page 10 */
    "PAT/SONG: launcher\0" " L: tracks R: pats\0" "PAT/SONG+pat: chain\0"
    " ALT+pat: at once\0" " ALT+trk: STACK\0" "again: song editor\0"
    " top row: slot\0" " rows 2-3: pattern\0" " bottom 1-8: bars\0"
    " 9-16: songs 1-8\0" " SH+slot: clear\0" "SH+PAT/SONG: song\0",
    /* page 11 */
    "PLAY: start/stop\0" "STOP: stop, rewind\0" "SH+SELECT: tempo\0"
    "SH+ALT+SELECT: x10\0" "SH+PLAY: clock out\0" "SH+DRUM: tap tempo\0"
    "SH+STEP: accent\0" "REC: record live\0" "STEP again: levels\0"
    "SH+mute btn: solo\0" "  tap/1A-1D: volume\0" "                \0"
    "KNOB: next bank\0",
    /* page 12 */
    "GRID: octave\0" "SELECT: track M1-8\0" "ALT+SEL: channel\0"
    "REC: record notes\0" "NOTE again: CHORD\0" "CHORD piano = key\0"
    " SH+piano: scales\0" "gaps: oct- inv oct+\0" " 3 slots, 4 triads\0"
    " right: 4 keyboards\0" " ALT+pad: pick it\0" "  +SEL ch +GRID oct\0",
    /* page 13 */
    "ALT+tap: pick group\0" "ALT+SEL/1A: channel\0" "ALT+1B: first note\0"
    "Top mute btn: 16lv\0" "REC: record hits\0" "GRID: groups 5-8\0"
    "SH+DRUM: tap tempo\0",
    /* page 14 */
    "Tap PERFORM: open\0" "Tap column: level\0" "1A-1D: fine tune\0"
    "SELECT: scroll\0" "Empty mute: add\0" "SH+mute: remove\0"
    "Mute+1A-C: CC/ch/c\0" "x2 UNIV\0",
    /* page 15 */
    "KNOB MODE: bank 1-4\0" "  tap; hold = roll\0" "Lit light: bank\0"
    "Own banks per mode\0" "BROWSER>Knobs: edit\0",
};
static const char *help_page(int g) { return g >= 6 && g <= 15 ? help_pages[g - 6] : ""; }
static mitem_t info_it = {.kind = MK_INFO};   /* the shortcut line menu_it handed out last */
#define MENU_ALL ((int)(sizeof MENU / sizeof MENU[0]))
#define MENU_PAGES 18
#define MENU_PAGE_MAX 15                            /* the most items one page may hold (draw_menu's arrays) */
static const char *const MENU_TITLE[MENU_PAGES] = {"Menu", "Note Map", "Playing", "Knobs", "Display", "Shortcuts",
    "Steps", "Hold step", "Hold mute", "Patterns", "PAT/SONG", "Playing", "Note mode", "Drum mode", "Faders", "Knobs", "Memory",
    "About"};   /* <= 10 characters: room before "BRW=back" */
static const uint8_t MENU_PARENT[MENU_PAGES] = {0, 0, 0, 0, 0, 0, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 0, 0};   /* where BROWSER goes back to */

static int menu_count(void)                         /* items on the open page */
{
    int n = 0;
    for (int k = 0; k < MENU_ALL; k++) if (MENU[k].grp == menu_grp) n++;
    for (const char *p = help_page(menu_grp); *p; p += strlen(p) + 1) n++;
    return n;
}
static const mitem_t *menu_it(int i)                /* the i-th item of the open page */
{
    for (int k = 0; k < MENU_ALL; k++) if (MENU[k].grp == menu_grp && i-- == 0) return &MENU[k];
    for (const char *p = help_page(menu_grp); *p; p += strlen(p) + 1)
        if (i-- == 0) { info_it.name = p; info_it.grp = menu_grp; return &info_it; }
    return &MENU[0];
}

static void menu_toast_set(const char *s) { cat(menu_toast, s); menu_toast_ms = ms_ticks ? ms_ticks : 1; dirty = true; }

/* Work in display order. CC tracks keep their slots in the scale. Validate
   every destination before changing any of the global track assignments. */
static void map_tracks(bool major)
{
    uint8_t notes[RT_DRUM_TRACKS] = {0};
    int root = map_root + 1;
    bool any = false;
    for (int rt = 0; rt < RT_DRUM_TRACKS; rt++) {
        if (rt_is_cc(rt)) continue;
        int note = major ? key_deg_note(root, KEY_DEFAULT_SCALE, rt) : root + rt;
        if (note > 127) { menu_toast_set("Root too high"); return; }
        notes[rt] = (uint8_t)note;
        any = true;
    }
    if (!any) { menu_toast_set("All CC"); return; }
    for (int rt = 0; rt < RT_DRUM_TRACKS; rt++)
        if (notes[rt]) rt_set_track_note(rt, notes[rt]);
    edited_global();
    menu_toast_set("Mapped");
}

static void map_chromatic(void) { map_tracks(false); }
static void map_major(void) { map_tracks(true); }

static void menu_save_now(void)
{
    bool any = global_dirty || (pat_dirty & ~pat_stuck) || uni_dirty();
    if (save_run || store2_busy()) menu_toast_set("busy, retry");
    else if (!any) menu_toast_set("nothing new");
    else { save_force = true; saver_start(); menu_toast_set("saving..."); }
}

static void menu_value(const mitem_t *m, char *o)
{
    *o = 0;
    switch (m->kind) {
    case MK_SUB: cat(o, ">"); break;
    case MK_ROOT: cat(o, note_name(map_root + 1)); break;
    case MK_ENUM: cat(o, m->names[*m->v < m->n ? *m->v : 0]); break;
    case MK_TEMPO: o = cat_int(o, BPM); cat(o, " bpm"); break;
    case MK_SWING: o = cat_int(o, G.swing); cat(o, "%"); break;
    case MK_PADVEL: cat_int(o, pad_velocity()); break;
    case MK_CLOCK: cat(o, G.clock_out ? "on" : "off"); break;
    case MK_ROOM: {                                 /* Memory page: what the shared step pool still has room for */
        uint32_t room = steps_room();
        if (m->n == 0) cat_int(o, (int)(room / ST_DRUM_SIZE));
        else if (m->n == 1) cat_int(o, (int)(room / ST_MEL_SIZE));
        else { o = cat_int(o, (int)(((ST_POOL - room) * 100u + ST_POOL - 1u) / ST_POOL)); cat(o, "%"); }   /* rounded up: full = 100 */
        break;
    }
    case MK_ABOUT:                                  /* About page: the crash read at boot (06 01 clears it) + the live misread count */
        crash_about_value(m->n, &crash_boot, t4_note.magic == T4_NOTE_MAGIC ? t4_note.count : 0u, FW_VERSION, BUILD_ID, o);
        break;
    case MK_KSEC: cat(o, NM_KCTX[menu_kc % KC_N]); break;
    case MK_KBANK: cat_int(o, (*kc_bank(menu_kc) & 3) + 1); break;
    case MK_KSEL: { char kn[3] = {(char)('1' + (*kc_bank(menu_kc) & 3)), (char)('A' + (menu_knob & 3)), 0}; cat(o, kn); break; }   /* bank + knob: 3C */
    case MK_KFN: {
        int f = kb_fn(menu_kc, *kc_bank(menu_kc), menu_knob);
        kb_fn_name(o, f);
        break;
    }
    case MK_KCH: o = cat(o, "ch "); cat_int(o, kb_chan(menu_kc, *kc_bank(menu_kc), menu_knob)); break;
    case MK_KMODE: cat(o, NM_KMODE[*kc_abs(menu_kc, *kc_bank(menu_kc), menu_knob) ? 1 : 0]); break;
    case MK_KBANKS: cat(o, menu_kc == KC_PATTERN ? (G.pat_knob_banks >= 1 && G.pat_knob_banks <= 4 ? NM_KBANKS[G.pat_knob_banks - 1] : "2") : "4"); break;
    default: break;
    }
}

static void menu_turn(int d)
{
    if (!menu_edit) {
        menu_sel += d > 0 ? 1 : -1;
        if (menu_sel < 0) menu_sel = 0;
        if (menu_sel > menu_count() - 1) menu_sel = menu_count() - 1;
        return;
    }
    const mitem_t *m = menu_it(menu_sel);
    int b = *kc_bank(menu_kc) & 3, big = fire_held(IN_SHIFT) ? 10 : 1;   /* SHIFT = steps of 10 (tempo, CC numbers) */
    switch (m->kind) {
    case MK_TEMPO: { int t = (int)BPM + (d > 0 ? big : -big); BPM = (uint16_t)(t < 40 ? 40 : t > 300 ? 300 : t); touched_global(); return; }
    case MK_SWING: { int s = G.swing + (d > 0 ? 1 : -1); G.swing = (uint8_t)(s < 50 ? 50 : s > 75 ? 75 : s); touched_global(); return; }
    case MK_PADVEL: { int x = pad_velocity() + d * big; G.pad_vel = (uint8_t)(x < 1 ? 1 : x > 127 ? 127 : x); edited_global(); return; }
    case MK_CLOCK: if ((d > 0) != (G.clock_out != 0)) clock_out_toggle(); return;
    case MK_KSEC: { int c = menu_kc + (d > 0 ? 1 : -1); menu_kc = c < 0 ? 0 : c >= KC_N ? KC_N - 1 : c; return; }   /* v0.40: no MPC section */
    case MK_KBANK: { int nb = b + (d > 0 ? 1 : -1); int top = menu_kc == KC_PATTERN ? (G.pat_knob_banks ? G.pat_knob_banks : 2) - 1 : 3; *kc_bank(menu_kc) = (uint8_t)(nb < 0 ? 0 : nb > top ? top : nb); touched_global(); return; }
    case MK_KSEL: { int k = menu_knob + (d > 0 ? 1 : -1); menu_knob = k < 0 ? 0 : k > 3 ? 3 : k; return; }
    case MK_KFN: kb_fn_step(menu_kc, b, menu_knob, d, big); return;   /* the list: swing, tempo, pad velocity, CC 1 .. CC 127 */
    case MK_KCH: { int c = kb_chan(menu_kc, b, menu_knob) + (d > 0 ? 1 : -1); *kc_ch(menu_kc, b, menu_knob) = (uint8_t)(c < 1 ? 1 : c > 16 ? 16 : c); edited_global(); return; }
    case MK_KMODE: *kc_abs(menu_kc, b, menu_knob) = d > 0 ? 1 : 0; edited_global(); return;
    case MK_KBANKS: if (menu_kc == KC_PATTERN) { int n = (int)(G.pat_knob_banks ? G.pat_knob_banks : 2) + (d > 0 ? 1 : -1); G.pat_knob_banks = (uint8_t)(n < 1 ? 1 : n > 4 ? 4 : n); if (*kc_bank(KC_PATTERN) >= G.pat_knob_banks) *kc_bank(KC_PATTERN) = G.pat_knob_banks - 1; edited_global(); } return;
    default: break;
    }
    int v = (int)*m->v + (d > 0 ? 1 : -1);
    if (v < 0) v = 0;
    if (v > (int)m->n - 1) v = (int)m->n - 1;
    *m->v = (uint8_t)v;
    if (m->kind == MK_ROOT) return;                 /* only applying a map changes saved settings */
    if (m->v == &G.autosave_off) { save_force = true; edited_global(); }   /* the setting itself always saves */
    else edited_global();
}

static void menu_push(void)                         /* SELECT pushed */
{
    const mitem_t *m = menu_it(menu_sel);
    if (m->kind == MK_ACT) m->act();
    else if (m->kind == MK_SUB) { menu_grp = m->n; menu_sel = 0; menu_edit = false; }
    else if (m->kind == MK_INFO || m->kind == MK_ROOM || m->kind == MK_ABOUT) return;   /* a shortcut line / a readout: nothing to change */
    else menu_edit = !menu_edit;
}

static void menu_back(void)                         /* BROWSER: finish an edit, else up a page, else close */
{
    if (menu_edit) menu_edit = false;
    else if (menu_grp) {
        int from = menu_grp;
        menu_grp = MENU_PARENT[from < MENU_PAGES ? from : 0]; menu_sel = 0;
        for (int i = 0; i < menu_count(); i++) { const mitem_t *m = menu_it(i); if (m->kind == MK_SUB && m->n == from) menu_sel = i; }
    } else menu_on = false;
}

/* A press while a menu or lights are showing. true = it was used here (the normal handler must not see it). */
static bool overlay_event(int idx, int pad)
{
    if (menu_on) {
        if (idx == IN_BROWSER) menu_back();
        else if (idx == IN_SELECT) menu_push();
        else if (idx == IN_PLAY || idx == IN_STOP || idx == IN_SHIFT || idx == IN_ALT) return false;   /* transport + modifiers still work */
        dirty = true;
        return true;
    }
    if (idx == IN_BROWSER) {
        map_root = (is_cc(0) ? DEF_NOTE[0] : tnote(0)) - 1;
        menu_on = true; menu_edit = false; menu_grp = 0; menu_sel = 0; menu_kc = kctx(); dirty = true;
        return true;
    }
    (void)pad;
    return false;
}

/* unsaved changes: a save pending / running, or (with AUTOSAVE off) anything waiting for SAVE NOW */
static bool unsaved(void)
{
    return save_due || save_lazy_due || save_run || save_waiting_compact || uni_unsaved() || (G.autosave_off && (global_dirty || (pat_dirty & ~pat_stuck)));
}

static void __attribute__((noinline)) draw_menu(void)
{
    scr_menu_row_t rows[MENU_PAGE_MAX];
    char vals[MENU_PAGE_MAX][14];
    int n = menu_count();
    if (n > MENU_PAGE_MAX) n = MENU_PAGE_MAX;       /* (wiring_test keeps every page within it) */
    for (int i = 0; i < n; i++) {
        const mitem_t *m = menu_it(i);
        menu_value(m, vals[i]);
        rows[i].name = m->name; rows[i].value = vals[i];
    }
    const char *note = (menu_toast_ms && ms_ticks - menu_toast_ms < 2000) ? menu_toast : menu_edit ? "SEL=set" : "BRW=back";
    scr_menu(MENU_TITLE[menu_grp], note, rows, n, menu_sel, menu_edit, unsaved());
}


/* ---------- MUTE patch browser (ranges generated from the supplied patch CSV) ---------- */
typedef struct { uint8_t msb, lsb, pc; } patch_value_t;
static const uint8_t patch_synth_categories[36] = {
    0,1,2,3,4,6,7,8,9,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38
};
static const uint8_t patch_rhythm_categories[3] = {5,10,11};
static int patch_category(void)
{
    if (patch_rhythm_active) return patch_rhythm_categories[patch_rhythm_sel % 3];
    return patch_synth_sel ? patch_synth_categories[patch_synth_sel - 1] : -1;
}
static int patch_count(void)
{
    int c = patch_category();
    if (c < 0) {
        int n = 0;
        for (int i = 0; i < PATCH_TOTAL; i++) if (G.patch_favourites[i >> 3] & (1u << (i & 7))) n++;
        return n;
    }
    return patch_category_count[c];
}
static bool patch_lookup(int cat_id, int index, patch_value_t *out)
{
    if (cat_id < 0 || cat_id >= PATCH_CAT_N || index < 1 || index > patch_category_count[cat_id]) return false;
    int left = index;
    for (int i = 0; i < PATCH_RANGE_N; i++) {
        const patch_range_t *r = &patch_ranges[i];
        if (r->category != cat_id) continue;
        int n = (int)r->pc_end - r->pc_start + 1;
        if (left > n) { left -= n; continue; }
        out->msb = r->msb; out->lsb = r->lsb;
        out->pc = (uint8_t)(r->pc_start + left - 1);
        return true;
    }
    return false;
}
static bool patch_favourite(int cat_id, int index)
{
    if (cat_id < 0 || cat_id >= PATCH_CAT_N || index < 1 || index > patch_category_count[cat_id]) return false;
    int bit = patch_category_base[cat_id] + index - 1;
    return (G.patch_favourites[bit >> 3] & (1u << (bit & 7))) != 0;
}
static bool patch_favourite_set(int cat_id, int index, bool on)
{
    if (cat_id < 0 || cat_id >= PATCH_CAT_N || index < 1 || index > patch_category_count[cat_id]) return false;
    int bit = patch_category_base[cat_id] + index - 1;
    uint8_t mask = (uint8_t)(1u << (bit & 7));
    bool old = (G.patch_favourites[bit >> 3] & mask) != 0;
    if (old == on) return false;
    if (on) G.patch_favourites[bit >> 3] |= mask;
    else G.patch_favourites[bit >> 3] &= (uint8_t)~mask;
    return true;
}
static bool patch_favourite_at(int position, int *cat_id, int *index, patch_value_t *value)
{
    if (position < 0) return false;
    for (int c = 0; c < PATCH_CAT_N; c++) {
        for (int i = 1; i <= patch_category_count[c]; i++) {
            if (!patch_favourite(c, i)) continue;
            if (position-- == 0) {
                *cat_id = c; *index = i;
                return patch_lookup(c, i, value);
            }
        }
    }
    return false;
}
static bool patch_selected(int *cat_id, int *index, patch_value_t *value)
{
    int c = patch_category();
    if (c < 0) return patch_favourite_at((int)patch_index - 1, cat_id, index, value);
    *cat_id = c; *index = patch_index;
    return patch_lookup(c, patch_index, value);
}
static void patch_send_selected(void)
{
    int cat_id, index;
    patch_value_t v;
    if (patch_target_track < 0 || patch_target_track >= RT_TRACKS ||
        !patch_selected(&cat_id, &index, &v)) return;
    uint8_t ch = (uint8_t)(rt_channel(patch_target_track) - 1);
    midi_send3((uint8_t)(0xB0 | ch), 0, v.msb);
    midi_send3((uint8_t)(0xB0 | ch), 32, v.lsb);
    midi_send2((uint8_t)(0xC0 | ch), v.pc);
}
static void patch_scroll(int delta)
{
    int n = patch_count();
    if (n <= 0 || !delta) return;
    int dir = delta > 0 ? 1 : -1;
    int ticks = delta > 0 ? delta : -delta;
    while (ticks--) {
        int next = (int)patch_index + dir;
        if (next < 1 || next > n) break;
        patch_index = (uint16_t)next;
        patch_send_selected();
    }
    dirty = true;
}
static void patch_category_turn(bool rhythm, int delta)
{
    int max = rhythm ? 3 : 37;                      /* SAVED + 36 synthesis groups */
    int cur = rhythm ? patch_rhythm_sel : patch_synth_sel;
    int ticks = delta > 0 ? delta : -delta, dir = delta > 0 ? 1 : -1;
    while (ticks--) {
        int next = cur + dir;
        if (next < 0) next = 0;
        if (next >= max) next = max - 1;
        cur = next;
    }
    if (rhythm) { patch_rhythm_sel = (uint8_t)cur; patch_rhythm_active = true; }
    else { patch_synth_sel = (uint8_t)cur; patch_rhythm_active = false; }
    patch_index = 1;
    dirty = true;
}
static void patch_favourite_turn(int delta)
{
    int cat_id, index;
    patch_value_t value;
    if (!patch_selected(&cat_id, &index, &value)) { status_brief("no saved patches"); return; }
    bool add = delta > 0;
    if (patch_favourite_set(cat_id, index, add)) {
        edited_global();
        status_brief(add ? "favourite added" : "favourite removed");
        if (!add && patch_category() < 0) {
            int n = patch_count();
            if (!n) patch_index = 0;
            else if (patch_index > n) patch_index = (uint16_t)n;
        }
    } else status_brief(add ? "already saved" : "not saved");
    dirty = true;
}
static void draw_patch_view(void)
{
    char ctx[20], status[20], lines_buf[4][24];
    const char *lines[4] = {lines_buf[0], lines_buf[1], lines_buf[2], lines_buf[3]};
    int selected_cat = patch_category(), n = patch_count();
    if (selected_cat < 0) strcpy(ctx, "SAVED");
    else strcpy(ctx, patch_category_name[selected_cat]);
    char *o;
    if (patch_target_track >= 0 && patch_target_track < RT_TRACKS) {
        o = cat(status, "CH "); cat_int(o, rt_channel(patch_target_track));
    } else strcpy(status, "NO TRACK");
    int first = patch_index > 1 ? (int)patch_index - 1 : 1;
    int selected_row = patch_index ? (int)patch_index - first : 0;
    for (int row = 0; row < 4; row++) {
        int ix = first + row;
        lines_buf[row][0] = 0;
        if (ix > n || n <= 0) continue;
        int c, ci;
        patch_value_t v;
        bool ok;
        if (selected_cat < 0) {
            ok = patch_favourite_at(ix - 1, &c, &ci, &v);
            if (ok) {
                o = cat(lines_buf[row], patch_category_name[c]); o = cat(o, " #"); o = cat_int(o, ci); cat(o, "*");
            }
        } else {
            c = selected_cat; ci = ix; ok = patch_lookup(c, ci, &v);
            if (ok) {
                o = cat(lines_buf[row], "#"); o = cat_int(o, ci);
                if (patch_favourite(c, ci)) o = cat(o, "*");
                o = cat(o, " "); o = cat_int(o, v.msb); o = cat(o, "/"); o = cat_int(o, v.lsb);
                o = cat(o, "/"); cat_int(o, v.pc);
            }
        }
    }
    if (n <= 0) strcpy(lines_buf[0], "No favourites yet");
    scr_head_t hd = {"PATCHES", (int)BPM, G.swing, ext_clock ? 2 : G.clock_out ? 1 : 0,
                     playing || ext_playing, unsaved(), ctx, status};
    scr_header(&hd, false);
    scr_lines_invert(lines, (uint8_t)(1u << (selected_row > 3 ? 3 : selected_row)));
}

static void __attribute__((noinline)) render(void)
{
    char buf[24], *o;
    draw_clear();
    if (patch_view) { draw_patch_view(); return; }
    if (menu_on) { draw_menu(); return; }
    /* DRUM owns the complete 128x64 display: no generic sequencer header underneath. */
    if (mode == MODE_DRUM) {
        unsigned section = (unsigned)sonicell_section_get(sonicell_selected_section);
        unsigned bank = sonicell_effect_param_banks[section] % SONICELL_EFFECT_PARAM_BANKS;
        static const char *const chorus_names[4] = {"Off", "Chorus", "Delay", "GM2 Chorus"};
        char heading[24] = {0}, value[16];
        char *h = cat(heading, section == SONICELL_SECTION_CHORUS ? "4: " : section == SONICELL_SECTION_MFX1 ? "1: " : section == SONICELL_SECTION_MFX2 ? "2: " : "3: ");
        if (section == SONICELL_SECTION_CHORUS && sonicell_effect_type_valid[section]) cat(h, chorus_names[sonicell_effect_type_get(sonicell_effect_types, section)]);
        else if (sonicell_effect_type_valid[section]) { unsigned type = sonicell_effect_type_get(sonicell_effect_types, section); h = cat(h, type < 66u ? sonicell_mfx_names[type] : "UNKNOWN"); }
        else cat(h, "Reading effect...");
        draw_text(0, 1, heading, 1);
        draw_hline(0, 127, 12);
        for (unsigned k = 0; k < 4u; ++k) {
            unsigned parameter = bank * 4u + k;
            int y = 15 + (int)k * 12, scaled = 0;
            const char *label = sonicell_mfx_param_label(sonicell_effect_type_get(sonicell_effect_types, section), parameter);
            sonicell_mfx_param_info_t info;
            bool native = sonicell_mfx_param_info(sonicell_effect_type_get(sonicell_effect_types, section), parameter, &info);
            if (!label[0]) continue; /* effects expose only their real, catalogued parameters */
            draw_text(0, y, label, 1);
            if (sonicell_effect_param_valid[section][parameter]) {
                int raw = sonicell_effect_params[section][parameter];
                if (native) {
                    (void)sonicell_mfx_param_format(&info, raw, value, sizeof value);
                    scaled = sonicell_mfx_param_percent(&info, raw);
                } else {
                    scaled = ((raw - SONICELL_EFFECT_PARAM_MIN) * 100 + 20000) / 40000;
                    if (scaled < 0) scaled = 0;
                    if (scaled > 100) scaled = 100;
                    value[0] = 0; cat_int(value, scaled);
                }
            } else strcpy(value, "--");
            draw_rect(0, y + 8, 127, y + 11);
            if (sonicell_effect_param_valid[section][parameter] && scaled > 0)
                draw_fill(1, y + 9, 1 + (scaled * 125) / 100, y + 10, 1);
            draw_text(78, y, value, 1);
        }
        return;
    }
    if (pop_kind && ms_ticks - pop_ms < 1200) {      /* tempo / swing: the number, big, for a moment after a change */
        if (pop_kind == 1) scr_popup("Tempo", BPM, "bpm", BPM, 40, 300, unsaved());
        else if (pop_kind == 2) scr_popup("Swing", G.swing, "%", G.swing, 50, 75, unsaved());
        else {                                      /* v0.49 (a tester's ask): which UNIVERSAL page, big */
            char t[16] = "Page  "; uint32_t ln; const uint8_t *r = uni_base(G.uni_page, &ln);
            for (int i = 1; r && i <= UNI_NAME; i++) t[5 + i] = (char)r[i];
            scr_popup(t, G.uni_page + 1, "of 8", G.uni_page, 0, UNI_PAGES - 1, unsaved());
        }
        return;
    }
    pop_kind = 0;
    char left[24], ctx[16], stat[24];
    o = cat(left, "PAT "); o = cat_int(o, CURPAT + 1);
    if (queued_pat >= 0) { o = cat(o, ">"); o = cat_int(o, queued_pat + 1); }
    bool step_held = held_t >= 0 && hold.n && held_row < 0 && ctl_held_long(hold.e[hold.n - 1].at, ms_ticks) && (steps_get(CURPAT, held_t, held_s) & 3);
    ctx[0] = stat[0] = 0;
    cat(stat, status_line);
    if (picker_on()) cat(ctx, "Patterns");
         else if (fader_mode()) {
        if (mode == MODE_FADER && held_row >= 0 && held_row_t < G.fad_n) { cat(ctx, "Fader"); stat[0] = 0; }
        else {
            fset_t s = fset();
            int rows = s.n + (s.n < MAXFADERS ? 1 : 0), top = *s.top;
            cat(ctx, "Faders");
            o = cat(stat, "F"); o = cat_int(o, top + 1); o = cat(o, "-"); o = cat_int(o, top + VIEW_ROWS < rows ? top + VIEW_ROWS : rows);
            o = cat(o, "/"); cat_int(o, s.n);
        }
    }
    else if (mode == MODE_UNI) {                    /* v0.31: "Univ P3/8 name", or what is being edited */
        cat(ctx, uni_ed ? "Edit" : "Univ");
        if (uni_ed == 1) {
            if (uni_ed_idx >= UNI_BTN_VPAD) { o = cat(stat, "mute btn "); o = cat_int(o, uni_ed_idx - UNI_BTN_VPAD + 1); }   /* v0.49 */
            else { o = cat(stat, "pad "); o = cat_int(o, uni_ed_idx / 16 + 1); o = cat(o, "-"); o = cat_int(o, uni_ed_idx % 16 + 1); }
            if (uni_ed_layer) cat(o, " SHIFT");
        } else if (uni_ed == 2) {
            if (uni_ed_idx == UNI_SEL_SLOT) cat(stat, "SELECT");   /* v0.49 */
            else { o = cat(stat, "knob "); *o++ = (char)('1' + (uni_ed_idx >> 2)); *o++ = (char)('A' + (uni_ed_idx & 3)); *o = 0; }
        } else if (!status_line[0]) {
            o = cat(stat, "P"); o = cat_int(o, G.uni_page + 1); o = cat(o, "/8 ");
            if (fire_held(UNI_LAYER_BTN)) o = cat(o, "SHIFT ");
            uint32_t ln; const uint8_t *r = uni_base(G.uni_page, &ln);
            int n = UNI_NAME;
            while (r && n > 0 && r[n] == ' ') n--;  /* (name bytes 1-8, trailing spaces off) */
            for (int i = 1; r && i <= n; i++) *o++ = (char)r[i];
            *o = 0;
        }
    }
    else if (mode == MODE_MUTE) {
        cat(ctx, solo_v ? "MUTE solo" : "MUTE");
        if (fire_held(IN_ALT)) {
            o = cat(stat, "Bank "); *o++ = (char)('A' + (mute_pat_page & 3)); *o = 0;
        } else {
            /* Keep the playback/bar position in its stable header field;
               transient status messages and CC feedback use the right overlay. */
            o = cat(stat, "Bar "); cat_int(o, (int)play_start_page + 1);
        }
    }
     else if (step_held) {                           /* "T1 #5" + "v100 pg1"; several held: "3 sel" + "v60-127 pg1" */
        int lo = 127, hi = 1;
        for (int i = 0; i < hold.n; i++) {
            step_t hv;
            if (!steps_read(CURPAT, hold.e[i].t, hold.e[i].s, &hv)) continue;
            int vv = ctl_step_vel(LEVEL_VEL[hv.b & 3], hv.vel);
            if (vv < lo) lo = vv;
            if (vv > hi) hi = vv;
        }
        if (hold.n > 1) { o = cat_int(ctx, hold.n); cat(o, " sel"); }
        else { o = cat(ctx, track_name_rt(held_t)); o = cat(o, " #"); cat_int(o, held_s + 1); }
        o = cat(stat, "v"); o = cat_int(o, lo);
        if (hi > lo) { o = cat(o, "-"); o = cat_int(o, hi); }
        cat(o, knob_page ? " pg2" : " pg1");
    }
    else if (held_row >= 0) { cat(ctx, "Track "); cat(ctx, mode == MODE_STEP ? track_name_rt(held_row_t) : track_name(held_row_t)); stat[0] = 0; }
    else if (trkvol) {                              /* v0.23: the track volume faders; which tracks are on the rows */
        cat(ctx, "Volume");
        o = cat(stat, track_name(vtrack(view_top))); o = cat(o, "-"); cat(o, track_name(vtrack(view_top + VIEW_ROWS - 1)));
    }
    else { o = cat(ctx, "P"); o = cat_int(o, page + 1); o = cat(o, "/"); cat_int(o, PAGES); }
    int inspect_track = armed_track;
    bool inspect_peek = false;
    if (inspect_track < 0 && mode == MODE_MUTE && held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks)) {
        inspect_track = held_mute_track;
        inspect_peek = true;
    }
    if (inspect_track >= 0 && inspect_track < RT_TRACKS) {
        cat(ctx, inspect_peek ? "Track preview" : "Track armed");
        stat[0] = 0;
    }
    {
        scr_head_t hd = {left, (int)BPM, G.swing, ext_clock ? 2 : G.clock_out ? 1 : 0, playing || ext_playing, unsaved(), ctx, stat};
        scr_header(&hd, step_held);
        if (mode == MODE_MUTE) {
            /* Replace the textual Bar N status with a compact pattern-length
               timeline. Filled = current playback bar; outlined = other bars. */
            int bars = pat_bars(CURPAT);
            if (bars < 1) bars = 1;
            if (bars > 8) bars = 8;
            int active = (playing || ext_playing)
                       ? (int)(((gstep ? gstep - 1u : 0u) / PAGE) % (uint32_t)bars)
                       : (int)play_start_page;
            if (active < 0) active = 0;
            if (active >= bars) active = bars - 1;
            /* Use the entire top header row for the bar timeline. Each bar
               gets an equal-width block; the active block is filled. */
            draw_fill(0, 0, 127, 8, 0);
            int gap = 2, total_gap = (bars - 1) * gap;
            int block_w = (128 - total_gap) / bars;
            for (int b = 0; b < bars; b++) {
                int x = b * (block_w + gap);
                int x2 = (b == bars - 1) ? 127 : x + block_w - 1;
                if (b == active) draw_fill(x, 1, x2, 7, 1);
                else draw_rect(x, 1, x2, 7);
            }
        }
        if (mode == MODE_MUTE && pat_live_cc >= 0 && (uint32_t)(ms_ticks - pat_live_cc_ms) < 900u) {
            char ccbuf[16];
            o = cat(ccbuf, "CC"); o = cat_int(o, pat_live_cc); o = cat(o, ":"); cat_int(o, pat_live_value);
            draw_fill(78, 0, 127, 8, 0);
            draw_text(80, 0, ccbuf, 1);
        }
        /* Bank label takes priority over the live-CC overlay while ALT is held. */
        if (mode == MODE_MUTE && fire_held(IN_ALT) && !fire_held(IN_SHIFT)) {
            char bank[8] = "Bank A";
            bank[5] = (char)('A' + (mute_pat_page & 3));
            draw_fill(80, 0, 127, 8, 0);
            draw_text(90, 0, bank, 1);
        }
    }
    if (inspect_track >= 0 && inspect_track < RT_TRACKS && !(mode == MODE_MUTE && mute_cc_view)) {
        char L0[24], L1[24], L2[24], L3[24];
        o = cat(L0, track_name_rt(inspect_track));
        cat(o, inspect_peek ? "  preview" : "  ARMED");
        o = cat(L1, "MIDI ch "); cat_int(o, rt_channel(inspect_track));
        o = cat(L2, "Note ");
        if (rt_track_is_melodic(inspect_track)) cat(o, "PER-STEP");
        else { o = cat(o, note_name(rt_note(inspect_track))); o = cat(o, " #"); cat_int(o, rt_note(inspect_track)); }
        o = cat(L3, "Length "); o = cat_int(o, rt_tlen(CURPAT, inspect_track)); cat(o, " steps");
        const char *lp[4] = {L0, L1, L2, L3};
        scr_lines(lp);
    } else if (picker_on()) {                       /* the pattern picker */
        int p = CURPAT;
        draw_text(0, 28, "Patterns: tap one", 1);
        o = cat(buf, "P"); o = cat_int(o, p + 1); o = cat(o, pat_empty(p) ? " (empty)" : "");
        draw_text(0, 37, buf, 1);
        o = cat(buf, "1A color "); cat(o, FAD_COL_NAME[pat_col_idx(p)]);
        draw_text(0, 46, buf, 1);
     } else if (mode == MODE_MUTE) {                 /* v0.40 MUTE mode */
        if (mute_cc_view) {
            int rt = armed_track >= 0 && armed_track < RT_TRACKS ? armed_track :
                     held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks) ? held_mute_track : -1;
            int bank = 0;                         /* MUTE has one fixed CC bank */
            draw_fill(0, 0, 127, 63, 0);             /* use the complete OLED for the four-column readout */
            if (rt >= 0) {
                char heading[24];
                o = cat(heading, track_name_rt(rt));
                o = cat(o, "  CC BANK "); cat_int(o, bank + 1);
                draw_text(2, 1, heading, 1);
                draw_hline(0, 127, 10);
                for (int k = 0; k < 4; k++) {
                    int x = k * 32;
                    int cc = kb_fn(KC_PATTERN, bank, k);
                    int slot = pattern_fader_slot(rt_channel(rt), cc, false, 64);
                    int value = slot >= 0 ? fad_val_get(slot) : 64;
                    char label[12];
                    o = cat(label, "CC"); cat_int(o, cc);
                    int tw = (int)strlen(label) * 6;
                    draw_text(x + (32 - tw) / 2, 17, label, 1);
                    /* Three large seven-segment digits fit each 32 px column. */
                    static const uint8_t segs[10] = {63,6,91,79,102,109,125,7,127,111};
                    int digits[3] = {value / 100, (value / 10) % 10, value % 10};
                    for (int d = 0; d < 3; d++) {
                        int dx = x + 3 + d * 9, y = 38;
                        uint8_t s = segs[digits[d]];
                        if (s & 1)  draw_fill(dx + 1, y,     dx + 5, y + 1, 1);
                        if (s & 2)  draw_fill(dx + 6, y + 1, dx + 7, y + 6, 1);
                        if (s & 4)  draw_fill(dx + 6, y + 8, dx + 7, y + 13, 1);
                        if (s & 8)  draw_fill(dx + 1, y + 14,dx + 5, y + 15, 1);
                        if (s & 16) draw_fill(dx,     y + 8, dx + 1, y + 13, 1);
                        if (s & 32) draw_fill(dx,     y + 1, dx + 1, y + 6, 1);
                        if (s & 64) draw_fill(dx + 1, y + 7, dx + 5, y + 8, 1);
                    }
                    if (k < 3) draw_vline(x + 31, 14, 60);
                }
            } else {
                draw_text(2, 1, "NO TRACK ARMED", 1);
                draw_hline(0, 127, 10);
                draw_text(2, 27, "Arm a track or hold", 1);
                draw_text(2, 38, "a MUTE pad to view", 1);
                draw_text(2, 49, "its four CC values", 1);
            }
        } else {
            /* v0.40d: one line per row button, top to bottom, beside them (the header already says MUTE / MUTE solo) */
            static const char *const TM[MT_N] = {"once", "beat", "bar", "pattern"};
            char tl[20]; cat(cat(tl, "4 timing: "), TM[G.mute_timing % MT_N]);
            static char cl[20];                         /* v0.41: the chain, or how to make one */
            if (chain_n) { o = cat(cl, "chain"); for (int k = 0; k < chain_n && o - cl < 16; k++) { o = cat(o, k ? ">" : " "); o = cat_int(o, chain[k] + 1); } }
            else cat(cl, "PAT/SONG+pat: chain");   /* v0.48: was "SH+pattern" (SHIFT until v0.44) */
            const char *L[4] = {"1 snapshot recall", "2 snapshot save", cl, tl};
            if (fire_held(IN_ALT)) {                    /* ALT: STACK membership */
                L[0] = "STACK mode";
                L[1] = "ALT+track: stack on/off";
                L[2] = "lit = STACK enabled";
                L[3] = "STACK tracks layer";
            }
            scr_lines_invert(L, (uint8_t)(((mute_snapshot_recall_pending || (int32_t)(mute_snapshot_recall_until - ms_ticks) > 0) ? 1u : 0u) | ((int32_t)(mute_snapshot_save_until - ms_ticks) > 0 ? 2u : 0u)));
        }
    } else if (mode == MODE_FADER && held_row >= 0 && held_row_t < G.fad_n) {   /* setting up a fader */
        int f = held_row_t;
        o = cat(buf, "Fader "); cat_int(o, f + 1);
        draw_text(0, 28, buf, 1);
        o = cat(buf, "1A CC "); cat_int(o, fad_cc_get(f));
        draw_text(0, 37, buf, 1);
        o = cat(buf, "1B ch "); cat_int(o, fad_ch_get(f));
        draw_text(0, 46, buf, 1);
        o = cat(buf, "1C "); cat(o, FAD_COL_NAME[fad_col_get(f) & 15]);
        draw_text(0, 55, buf, 1);
        draw_text(50, 28, "SH+row=del", 1);
    } else if (fader_mode()) {
        fset_t s = fset();
        scr_fader_t fl[4];
        for (int r = 0; r < VIEW_ROWS; r++) {
            int f = *s.top + r;
            fl[r].used = f < s.n ? 1 : f == s.n ? 0 : -1;
            fl[r].num = f + 1; fl[r].cc = f < s.n ? fad_cc_get(f) : 0; fl[r].val = f < s.n ? fad_val_get(f) : 0;
        }
        scr_faders(fl);
    } else if (mode == MODE_UNI && uni_ed) {        /* v0.31: editing a pad / a knob on the Fire */
        char L[4][20];
        if (uni_ed == 1) {
            const uint8_t *e = uni_entry(G.uni_page, uni_pad_key(uni_ed_idx, uni_ed_layer));
            uni_pad_lines(e ? uni_pad_of(e) : uni_pad_blank(), uni_ed_kpage, uni_ed_layer, L);
        } else {
            const uint8_t *e = uni_entry(G.uni_page, uni_knob_key(uni_ed_idx));
            uni_knob_lines(e ? uni_knob_of(e) : uni_knob_blank(), L);
        }
        const char *const lp[4] = {L[0], L[1], L[2], L[3]};
        scr_lines(lp);
    } else if (mode == MODE_UNI) {                  /* v0.31: the knob bank's 4 knobs */
        char lab[4][20];
        const char *lp[4];
        int val[4], used[4], any = 0;
        for (int k = 0; k < 4; k++) {
            int slot = (G.uni_bank & 3) * 4 + k;
            uni_knob_t kn;
            used[k] = uni_knob_get(G.uni_page, slot, &kn);
            if (!used[k]) kn = uni_knob_blank();
            uni_knob_row(kn, slot, lab[k]);
            val[k] = uni_kv[G.uni_page][slot];
            lp[k] = lab[k];
            any |= used[k];
        }
        uint32_t ln;
        if (!any && !uni_base(G.uni_page, &ln) && !uni_has_slots(G.uni_page, UNI_ALL)) {
            static const char *const EMPTY[4] = {"(empty page)", "set up on the ORC", "or ALT + tap a pad", "GRID < > = page"};
            scr_lines(EMPTY);
        } else {
            int mark = -1;
            if (uni_last_knob >= 0 && uni_last_knob >> 2 == (G.uni_bank & 3)) mark = uni_last_knob & 3;
            scr_uni_knobs(lp, val, used, mark);
        }
     } else if (step_held) {                         /* step settings (the header names the step and the page) */
        step_t sv; steps_read(CURPAT, held_t, held_s, &sv);
        uint8_t b = sv.b;
        if (!rt_track_is_melodic(held_t)) {       /* T1-T32 dedicated 1A-1D / 2A-2D editor */
            if (knob_page == 0) {
                o = cat(buf, rt_is_cc(held_t) ? "1A CC value " : "1A vel "); cat_int(o, ctl_step_vel(LEVEL_VEL[b & 3], sv.vel));
                draw_text(0, SCR_BODY_Y, buf, 1);
                o = cat(buf, "1B "); cat(o, COND_NAME[cond_of(sv.cond)]);
                draw_text(0, SCR_BODY_Y + SCR_ROW_H, buf, 1);
                o = cat(buf, "1C micro "); cat_int(o, step_offset(&sv));
                draw_text(0, SCR_BODY_Y + 2 * SCR_ROW_H, buf, 1);
                o = cat(buf, "1D gate "); cat_int(o, sv.held ? (sv.held + 127) / 128 : 1); cat(o, " steps");
                draw_text(0, SCR_BODY_Y + 3 * SCR_ROW_H, buf, 1);
            } else {
                o = cat(buf, "2A ratchet "); cat_int(o, step_ratchet(b));
                draw_text(0, SCR_BODY_Y, buf, 1);
                o = cat(buf, "2B chance "); cat_int(o, PROB_PCT[step_prob(b)]); cat(o, "%");
                draw_text(0, SCR_BODY_Y + SCR_ROW_H, buf, 1);
                o = cat(buf, "2C --");
                draw_text(0, SCR_BODY_Y + 2 * SCR_ROW_H, buf, 1);
                int hm = hold_of(sv.cond);
                o = cat(buf, "2D "); cat(o, hm == H_TIE ? "TIE" : hm == H_SLIDE ? "SLIDE" : "OFF");
                draw_text(0, SCR_BODY_Y + 3 * SCR_ROW_H, buf, 1);
            }
        } else if (knob_page == 0 && rt_is_cc(held_t)) {
            o = cat(buf, "1A CC value "); cat_int(o, ctl_step_vel(LEVEL_VEL[b & 3], sv.vel));
            draw_text(0, SCR_BODY_Y, buf, 1);
            o = cat(buf, "1B chance "); cat_int(o, PROB_PCT[step_prob(b)]); cat(o, "%");
            draw_text(0, SCR_BODY_Y + SCR_ROW_H, buf, 1);
            o = cat(buf, "1C note-off"); draw_text(0, SCR_BODY_Y + 2 * SCR_ROW_H, buf, 1);
            o = cat(buf, "1D timing"); draw_text(0, SCR_BODY_Y + 3 * SCR_ROW_H, buf, 1);
        } else if (knob_page == 0) {
            scr_step_t ss = {step_ratchet(b), PROB_PCT[step_prob(b)], true, "", step_offset(&sv)};
            char nb[16];
            uint8_t n = melodic_note(sv.note);
            o = cat(nb, note_name(n)); o = cat(o, " ("); o = cat_int(o, n); cat(o, ")");
            ss.note = nb;
            scr_step_bars(&ss);
        } else {
            o = cat(buf, "2A cond "); cat(o, COND_NAME[cond_of(sv.cond)]);
            draw_text(0, SCR_BODY_Y, buf, 1);
            uint8_t lcc = *lock_cc_p(held_t);
            if (is_cc(held_t)) {
                o = cat(buf, "2B value "); o = cat_int(o, sv.lock ? sv.lock - 1 : ctl_step_vel(LEVEL_VEL[sv.b & 3], sv.vel)); if (!sv.lock) cat(o, " (vel)");
            } else if (!lcc) cat(buf, "2B lock: set CC 1st");
            else if (!sv.lock) { o = cat(buf, "2B CC"); o = cat_int(o, lcc); cat(o, " --"); }
            else { o = cat(buf, "2B CC"); o = cat_int(o, lcc); o = cat(o, " = "); cat_int(o, sv.lock - 1); }
            draw_text(0, SCR_BODY_Y + SCR_ROW_H, buf, 1);
            int ci = chord_index(sv.ch2, sv.ch3, sv.ch4);
            o = cat(buf, "2C chord ");
            if (ci >= 0) cat(o, CHORDS[ci].name);
            else { if (sv.ch2 >= 0) o = cat(o, "+"); o = cat_int(o, sv.ch2); o = cat(o, " "); if (sv.ch3 >= 0) o = cat(o, "+"); o = cat_int(o, sv.ch3);
                   if (sv.ch4) { o = cat(o, " "); if (sv.ch4 > 0) o = cat(o, "+"); cat_int(o, sv.ch4); } }
            draw_text(0, SCR_BODY_Y + 2 * SCR_ROW_H, buf, 1);
            int hm = hold_of(sv.cond);
            o = cat(buf, "2D gate ");
            if (hm) cat(o, hm == H_TIE ? "TIE" : "SLIDE");
            else cat(cat_int(o, step_gate(b)), "%");
            draw_text(0, SCR_BODY_Y + 3 * SCR_ROW_H, buf, 1);
        }
    } else if (held_row >= 0) {
        int t = held_row_t;
        o = cat(buf, track_name(t));
        if (!is_cc(t)) o = cat_int(cat(o, " vol "), trk_level(t));
        else o = cat(o, " CC");
        if (row_knob4 == ROW_SHIFT) cat_int(cat(o, " sh "), row_delta);
        else if (!is_mel(t) && !is_cc(t)) cat(o, " note");
        draw_text(0, 28, buf, 1);
        uint8_t n = is_mel(t) ? m_cur[mel_cur_index(t)] : tnote(t);
        o = cat(buf, "1A ch "); o = cat_int(o, tchan(t)); o = cat(o, "  len "); cat_int(o, tlen(CURPAT, t));
        draw_text(0, 37, buf, 1);
        if (is_cc(t)) { o = cat(buf, "1B sends CC "); cat_int(o, n); }
        else { o = cat(buf, is_mel(t) ? "1B new " : "1B note "); o = cat(o, note_name(n)); o = cat(o, " ("); o = cat_int(o, n); cat(o, ")"); }
        draw_text(0, 46, buf, 1);
        uint8_t lcc = *lock_cc_p(t);
        if (is_cc(t)) cat(buf, "2B on a step: value");
        else if (lcc) { o = cat(buf, "1C lock CC "); cat_int(o, lcc); } else cat(buf, "1C lock CC: none");
        draw_text(0, 55, buf, 1);
    } else if (trkvol) {                            /* v0.23: one volume bar per track */
        char nm[4][6];
        const char *names[4];
        uint8_t val[4], mu[4];
        for (int r = 0; r < VIEW_ROWS; r++) {
            int t = vtrack(view_top + r);
            strcpy(nm[r], track_name(t)); names[r] = nm[r];
            val[r] = (uint8_t)trk_level(t); mu[r] = muted(t);
        }
        scr_levels(names, val, mu);
    } else {                                        /* the step view: dots per step, a playhead per track */
        char nm[4][6];
        const char *names[4];
        uint8_t lv[4][16], mu[4];
        int8_t hd[4];
        bool run = playing || ext_playing;
        uint32_t last = gstep ? gstep - 1 : 0;
        for (int r = 0; r < VIEW_ROWS; r++) {
            int t = step_view_track(r), len = step_view_len(CURPAT, t);
            strcpy(nm[r], track_name_rt(t)); names[r] = nm[r];
            mu[r] = step_view_muted(t);
            for (int c = 0; c < PAGE; c++) { int st = page * PAGE + c; step_t sv; lv[r][c] = st >= len ? 255 : steps_read(CURPAT, t, st, &sv) ? (uint8_t)(sv.vel ? (sv.vel < 80 ? LV_SOFT : sv.vel < 114 ? LV_NORMAL : LV_ACCENT) : (sv.b & 3)) : 0; }
            int hs = step_view_pos(t, last) - page * PAGE;
            hd[r] = (has_played && run && hs >= 0 && hs < PAGE) ? (int8_t)hs : -1;
        }
        scr_tracks(names, lv, mu, hd);
    }
}

/* ---------- faders ---------- */

static int fad_max_top(void) { fset_t s = fset(); return ctl_fset_max_top(s.n, 1, MAXFADERS, VIEW_ROWS); }
static void scroll_faders(int d)
{
    fset_t s = fset();
    (void)ctl_fset_scroll(s.top, d, fad_max_top());
    dirty = true;
}
static void fader_send(int f) { midi_send3((uint8_t)(0xB0 | (fad_ch_get(f) - 1)), fad_cc_get(f), fad_val_get(f)); }
static void fader_set(int f, int v)
{
    fset_t s = fset();
    if (f < 0 || f >= s.n) return;
    int nv = v < 0 ? 0 : v > 127 ? 127 : v;
    if (fad_val_get(f) == nv) return;
    fad_val_set(f, (uint8_t)nv);
    fader_send(f); touched_global();
    dirty = true;
}
/* v0.31c: a CC FROM THE HOST sets every fader on its channel + CC (e.g. REAPER's faders through the Pi). The host is the
   one telling us, so nothing is sent back, and it is not a save of its own: the level rides along with the next save.
   Only a repaint, and only when a changed fader is on screen (paint is coalesced: one per main-loop pass at most). */
static void fader_follow(uint8_t st, uint8_t num, uint8_t val)
{
    bool changed = false, visible = false;
    uint8_t ch = (uint8_t)((st & 15) + 1), cc = (uint8_t)(num & 127), v = (uint8_t)(val & 127);
    for (int i = 0; i < G.fad_n; i++) {
        if (fad_ch_get(i) != ch || fad_cc_get(i) != cc || fad_val_get(i) == v) continue;
        fad_val_set(i, v);
        changed = true;
        if (i >= fad_top && i < fad_top + VIEW_ROWS) visible = true;
    }
    /* External controller changes are authoritative: update state, never echo the CC back. */
    if (changed && mode == MODE_FADER && visible) dirty = true;
    if (changed && mode == MODE_MUTE && (cc == 7 || cc == 2)) {
        pat_live_cc = cc; pat_live_value = v; pat_live_cc_ms = ms_ticks;
        dirty = true;
    }
}
static int pattern_fader_slot(int ch, int cc, bool create, int fallback)
{
    for (int i = 0; i < G.fad_n; i++) if (fad_ch_get(i) == ch && fad_cc_get(i) == cc) return i;
    if (!create || G.fad_n >= MAXFADERS) return -1;
    int i = G.fad_n++;
    fad_ch_set(i, (uint8_t)ch); fad_cc_set(i, (uint8_t)cc);
    fad_col_set(i, (uint8_t)(i % 16)); fad_val_set(i, (uint8_t)fallback);
    edited_global(); return i;
}
static void fader_add(void)                         /* a new fader at the end: next channel, CC 7, next colour */
{
    if (G.fad_n >= MAXFADERS) return;
    int f = G.fad_n, prev = f ? f - 1 : -1;
    fad_cc_set(f, 7);
    fad_ch_set(f, (uint8_t)(prev >= 0 ? fad_ch_get(prev) % 16 + 1 : 1));
    fad_col_set(f, (uint8_t)(prev >= 0 ? (fad_col_get(prev) + 1) % 16 : 0));
    fad_val_set(f, 100);
    G.fad_n++;
    edited_global();
}
static void fader_remove(int f)                     /* the faders below move up */
{
    if (f < 0 || f >= G.fad_n) return;
    for (int i = f; i < G.fad_n - 1; i++) { fad_cc_set(i, fad_cc_get(i + 1)); fad_ch_set(i, fad_ch_get(i + 1)); fad_col_set(i, fad_col_get(i + 1)); fad_val_set(i, fad_val_get(i + 1)); }
    G.fad_n--;
    scroll_faders(0);
    edited_global();
}

/* ---------- inputs ---------- */

/* v0.47 (the owner, a tester's note): hold STEP + SELECT. STEP decides on release, so a hold can be a modifier. */
static bool step_down, step_used;               /* STEP is held / something was done with it held (no view flip on release) */
static bool step_mod(void) { return step_down && fire_held(IN_STEP); }
static void scroll_tracks(int d);
/* hold STEP + push SELECT: T1 <-> M1, back and forth */
static void jump_tracks(void)
{
    view_top = view_top < RT_DRUM_TRACKS ? RT_DRUM_TRACKS : 0;   /* STEP storage order: T1-T32, then M33-M56 */
    scroll_tracks(0);
    status_brief(view_top ? "melodic M33" : "drums T1");
}
/* v0.47 (a tester's idea, the owner's go): the 4 STEP knob banks (the CHANNEL / MIXER / USER 1 / USER 2 lights) are
   bookmarks too: each remembers where the track view was while it was on, KNOB MODE goes back there. */
static const uint8_t BANK_VIEW_DEF[4] = {0, 4, RT_DRUM_TRACKS, RT_DRUM_TRACKS + 4};   /* T1-T4, T5-T8, M1-M4, M5-M8 */
static int bank_view(int b) { int v = G.bank_view[b & 3] ? G.bank_view[b & 3] - 1 : BANK_VIEW_DEF[b & 3]; return v > RT_TRACKS - VIEW_ROWS ? RT_TRACKS - VIEW_ROWS : v; }
static void bank_view_apply(void) { view_top = bank_view(G.knob_bank); dirty = true; }
static void scroll_tracks(int d)
{
    if (fader_mode()) { scroll_faders(d); return; }
    view_top += d;
    if (view_top < 0) view_top = 0;
    if (view_top > RT_TRACKS - VIEW_ROWS) view_top = RT_TRACKS - VIEW_ROWS;
    if (view_top != bank_view(G.knob_bank)) { G.bank_view[G.knob_bank & 3] = (uint8_t)(1 + view_top); touched_global(); }   /* the bank's bookmark follows */
    dirty = true;
}

static void record_step_rt(int rt, uint8_t note, int lv, uint8_t vel, uint32_t now, uint16_t key);

/* Write a live note into track t at the nearest step (melodic tracks also keep its note). */
/* The pattern that will be playing on step g (g at most one step ahead: a bar start may switch). */
static int pattern_for_step(uint32_t g)
{
    if (g < gstep || g % PAGE || g == 0) return CURPAT;
    if (queued_pat >= 0) return queued_pat;
    if (chain_n && chain_left <= 0) return chain[(chain_i + 1) % chain_n];   /* v0.42 (a v0.41 miss): a chain's next entry */
    return CURPAT;
}

/* v0.49: entry i's note is over: its step sounds as long as it was held (held_units: at most one loop of the track).
   A chord keeps its longest note (the step's held is only ever raised; a new take on the step starts it at 0). */
static void rec_finish(int i, uint32_t now)
{
    int rt = recp[i].t, P = recp[i].p, s = recp[i].s, iv;
    recp[i].key = 0;
    step_t v;
    uint32_t u = held_units(now - recp[i].on_us, cur_step_us(), (uint32_t)rt_tlen(P, rt) * 128u);
    if (!u || !steps_read(P, rt, s, &v)) return;
    if (rt_track_is_melodic(rt)) {
        iv = (int)recp[i].note - (int)v.note;
        if (iv && iv != v.ch2 && iv != v.ch3 && iv != v.ch4) return;
    }
    if (v.held >= u) return;
    v.held = (uint16_t)u;
    steps_write(P, rt, s, &v);
    touched_pattern(P);
}
/* v0.49: remember a recorded melodic note until it is let go (the same key + note again replaces its old entry; a full
   table finishes its oldest note now, so a lost note-off never stops later notes getting their length) */
static void rec_pend_add(uint16_t key, int t, int P, int s, uint8_t note, uint32_t now)
{
    int f = -1, old = 0;
    for (int i = 0; i < NRECP && f < 0; i++) if (recp[i].key == key && recp[i].note == note) f = i;
    for (int i = 0; i < NRECP && f < 0; i++) if (!recp[i].key) f = i;
    if (f < 0) {
        for (int i = 1; i < NRECP; i++) if ((int32_t)(recp[i].on_us - recp[old].on_us) < 0) old = i;
        rec_finish(old, now); f = old;
    }
    recp[f].on_us = now; recp[f].key = key; recp[f].t = (uint8_t)t; recp[f].p = (uint8_t)P; recp[f].s = (uint8_t)s; recp[f].note = note;
}
static void rec_release(uint16_t key, uint32_t now)
{
    for (int i = 0; i < NRECP; i++) if (recp[i].key == key) rec_finish(i, now);
}
/* Pending recording entries use the same storage indexes as playback. */
static bool rec_held_rt(int rt, int P, int s, uint32_t now)
{
    bool h = false;
    for (int i = 0; i < NRECP; i++)
        if (recp[i].key && recp[i].t == rt && recp[i].p == P && recp[i].s == s) {
            if (now - recp[i].on_us < 2u * (uint32_t)rt_tlen(P, rt) * cur_step_us()) h = true;
            else rec_finish(i, now);
        }
    return h;
}

/* vel (v0.40) = the hit's exact velocity to keep (the 16-level pads), 0 = the level's;
   key (v0.49) = what lets it go (rec_release), 0 = no length (drums) */
static void record_step_rt(int rt, uint8_t note, int lv, uint8_t vel, uint32_t now, uint16_t key)
{
    if (rt < 0 || rt >= RT_TRACKS || !(playing || ext_playing)) return;
    /* The nearest step by when it SOUNDS (swing moves odd steps later): look at the step that last
       started, the one before and the next one. On a MIDI-triggered start, step zero is the first target. */
    uint32_t r = first_step_pending ? gstep : (gstep ? gstep - 1 : 0), S = cur_step_us(), W = cur_swing_us(), tr;
    if (playing) tr = step_start_us;                /* grid time of step r */
    else { if (!ext_step_len) { S = 0; } tr = ext_step_at - ((r & 1) ? W : 0); }
    uint8_t off = 0;                                /* v0.49 quantize off (G.rec_loose): the step it came after, + how far */
    uint32_t g = !S ? r : G.rec_loose ? loose_step(r, tr, S, W, now, &off) : nearest_sounding_step(r, tr, S, W, now);
    if (g >= gstep || (playing && pending >= 0 && (uint32_t)pending == g))
        rec_skip[rt] = (int32_t)g + 1;               /* that step hasn't played yet: don't play it twice */
    int P = pattern_for_step(g);                    /* a hit just before a bar that switches pattern goes into the NEW one */
    int s = (int)(g % (uint32_t)rt_tlen(P, rt));
    uint8_t old = steps_get(P, rt, s);
    bool ok = true;
    if (rt_track_is_melodic(rt)) {
        step_t v; steps_read(P, rt, s, &v);
        int iv = (int)note - (int)v.note;
        if (rec_chord_t == rt && rec_chord_g == g && (v.b & 3) && iv && iv >= -48 && iv <= 48) {
            /* another note on the same step while recording: add it to the chord (up to 4 notes, v0.43) */
            if (iv != v.ch2 && iv != v.ch3 && iv != v.ch4) {
                if (!v.ch2) v.ch2 = (int8_t)iv; else if (!v.ch3) v.ch3 = (int8_t)iv; else if (!v.ch4) v.ch4 = (int8_t)iv;
                ok = steps_write(P, rt, s, &v);
            }
        } else {                                    /* the first note: replaces the step's note and chord */
            v.b = (uint8_t)((v.b & ~3) | lv); v.note = note; v.ch2 = v.ch3 = v.ch4 = 0; v.vel = vel;
            v.off = off; v.held = 0; v.cond &= 0x0F;   /* v0.49: where it was played; how long when let go; no TIE / SLIDE */
            ok = steps_write(P, rt, s, &v);
        }
        rec_chord_t = rt; rec_chord_g = g;
        if (ok && key) rec_pend_add(key, rt, P, s, note, now);
    }
    else {                                          /* drums: never lowers a louder step (v0.40: by the velocity it sends) */
        step_t v; steps_read(P, rt, s, &v);
        bool accepted = !(old & 3) || ctl_step_vel(LEVEL_VEL[lv], vel) > ctl_step_vel(LEVEL_VEL[old & 3], v.vel);
        if (accepted) {
            v.b = (uint8_t)((old & ~3) | lv); v.vel = vel; v.off = off; v.cond &= ~STEP_TIMING;   /* v0.49: where it was played */
            v.held = 0;                         /* v0.51: a new drum hit starts a fresh recorded gate */
            ok = steps_write(P, rt, s, &v);
        }
        if (ok && accepted && key) rec_pend_add(key, rt, P, s, note, now);
    }
    if (!ok) { pool_full(); return; }
    touched_pattern(P);                             /* a live hit: saved with the next save / at STOP */
}

/* v0.39m: MIDI IN recording (GitHub issue 3). A note-on arriving on "FLAME seq" while REC records goes where the same
   note played on the pads would: a drum track already set to that note + channel; else a melodic track on that channel
   (the NOTE keyboard's track first), as melody / chord; else the first unused drum track takes the note + channel
   (record_hit, "rec>T5"). The velocity picks the level like 16 levels does. Nothing is played or echoed: the sender
   sounds its own notes. Not armed, stopped, or a velocity-0 note-on (= a note-off): nothing happens. */
static void record_in(uint8_t ch0, uint8_t note, uint8_t vel, uint32_t now)
{
    if (!rec_arm || !vel || note > 127 || ch0 > 15) return;
    int in_ch = G.midi_in_ch ? G.midi_in_ch : 16;
    if (armed_track >= 0 && armed_track < RT_TRACKS && ch0 != (uint8_t)(in_ch - 1)) return;
    if (!playing && !ext_playing && !ext_clock) start(now);
    int lv = vel < 80 ? LV_SOFT : vel < 114 ? LV_NORMAL : LV_ACCENT;
    if (armed_track >= 0 && armed_track < RT_TRACKS) {
        int rt = armed_track;
        if ((ch0 + 1) != in_ch) rt_set_track_channel(rt, (uint8_t)(ch0 + 1));
        if (!rt_track_is_melodic(rt)) rt_set_track_note(rt, note);
        edited_global();
        record_step_rt(rt, note, lv, vel, now, REC_KEY_MIDI(ch0, note));
        dirty = true;
        return;
    }

    uint8_t channel = (uint8_t)(ch0 + 1);
    int rt = -1;
    /* Match configured drum tracks across the complete T1-T32 range. CC tracks
       are not note destinations. Empty T25-T32 tracks only match if explicitly
       configured, mirroring the established T17-T24 behaviour. */
    for (int d = 0; d < RT_DRUM_TRACKS && rt < 0; d++) {
        bool configured = rt_track_note(d) != 0;
        if (!rt_is_cc(d) && rt_note(d) == note && rt_channel(d) == channel &&
            (d < DTRACKS || !steps_track_empty(d) || configured)) rt = d;
    }
    /* Prefer the first melodic track configured for the incoming MIDI channel. */
    for (int m = RT_DRUM_TRACKS; m < RT_TRACKS && rt < 0; m++)
        if (rt_channel(m) == channel) rt = m;

    if (rt < 0) {
        for (int d = 0; d < RT_DRUM_TRACKS && rt < 0; d++)
            if (!rt_is_cc(d) && steps_track_empty(d)) rt = d;
        if (rt < 0) { cat(status_line, "no track"); return; }
        rt_set_track_note(rt, note);
        rt_set_track_channel(rt, channel);
        G.pat_mute[CURPAT] &= ~(UINT64_C(1) << rt);
        edited_global();
        char *o = cat(status_line, "rec>"); cat(o, track_name_rt(rt));
    }
    record_step_rt(rt, note, lv, vel, now, REC_KEY_MIDI(ch0, note));
    dirty = true;
}
/* v0.40 mutes + solo, with MUTE mode's timing: while playing, "beat" / "bar" queue the change for that boundary (the
   pads blink until it lands), like the MPC5000 / MPC X mute quantise; stopped, it lands at once. */
static bool mutes_wait(void) { return (playing || ext_playing) && G.mute_timing % MT_N != MT_NOW; }
static void mute_flip(int t)
{
    int rt = engine_step_track(t);
    if (rt < 0 || rt >= RT_TRACKS) return;
    if (mutes_wait()) { pend_flip[CURPAT] ^= UINT64_C(1) << rt; dirty = true; return; }
    toggle_mute(t); touched_global(); dirty = true;
}
static void rt_mute_set(int rt, bool on)
{
    if (rt < 0 || rt >= RT_TRACKS) return;
    bool pending = ((G.pat_mute[CURPAT] >> rt) & 1u) ^ ((pend_flip[CURPAT] >> rt) & 1u);
    if (pending != on) {
        if (mutes_wait()) { pend_flip[CURPAT] ^= UINT64_C(1) << rt; dirty = true; }
        else { G.pat_mute[CURPAT] ^= UINT64_C(1) << rt; touched_global(); dirty = true; }
    }
}
static void rt_mute_flip(int rt)
{
    if (rt < 0 || rt >= RT_TRACKS) return;
    bool on = ((G.pat_mute[CURPAT] >> rt) & 1u) ^ ((pend_flip[CURPAT] >> rt) & 1u);
    rt_mute_set(rt, !on);
}

/* Apply a MUTE-pad trigger as one pattern-local transaction. Quantised
 * exclusive changes are queued as a single bitmask and land together. */
static void mute_trigger_rt(int rt)
{
    if (rt < 0 || rt >= RT_TRACKS) return;
    uint64_t stack = 0;
    for (int u = 0; u < RT_TRACKS; u++) if (stack56_get(G.mgrp, u)) stack |= UINT64_C(1) << u;
    uint64_t current = G.pat_mute[CURPAT] ^ pend_flip[CURPAT];
    uint64_t target = mute56_trigger_mask(rt, current, stack);
    uint64_t change = current ^ target;
    if (!change) return;
    bool queued = mutes_wait();
    uint64_t bit = UINT64_C(1) << rt;
    if (queued) {
        pend_flip[CURPAT] ^= change;
        mute_blink_mask[CURPAT] &= ~change;
        mute_white_mask[CURPAT] &= ~change;
        if (mode == MODE_MUTE) {
            uint64_t newly_muted = change & target;
            uint64_t newly_unmuted = change & ~target;
            if (newly_muted && newly_unmuted) {
                /* Exclusive column switch: old active pad keeps its colour;
                   the newly selected destination flashes white until launch. */
                mute_blink_mask[CURPAT] |= newly_muted;
                mute_white_mask[CURPAT] |= newly_unmuted;
            } else if ((current & bit) != (target & bit)) {
                /* A directly queued mute OR unmute flashes the pressed pad white
                   until the selected quantisation boundary applies the change. */
                mute_white_mask[CURPAT] |= bit;
            }
        }
    } else {
        mute_blink_mask[CURPAT] &= ~change;
        mute_white_mask[CURPAT] &= ~change;
        G.pat_mute[CURPAT] = target;
        touched_global();
    }
    dirty = true;
}
static uint64_t solo_next(void);
static void solo_to(uint64_t v);
static void step_row_mute_or_solo(int rt, bool solo)
{
    int legacy = rt_legacy_engine_track(rt);
    if (legacy < 0 || legacy >= TRACKS) return;
    uint64_t bit = UINT64_C(1) << legacy;
    if (solo) {
        uint64_t current = solo_next();
        solo_to(!current ? bit : (current & bit) ? 0 : current | bit);
    } else mute_trigger_rt(rt);
}
static uint64_t solo_next(void) { return pend_solo_set ? pend_solo : solo_v; }
static void solo_to(uint64_t v)
{
    if (mutes_wait()) { pend_solo = v; pend_solo_set = v != solo_v; }
    else { solo_v = v; pend_solo_set = false; }
    dirty = true;
}
/* queued mutes land: play_step at step g, or at once when the transport is stopped */
/* v0.41 MUTE mode's launcher. how: 0 = at the bar (stopped: at once), 1 = add to the chain, 2 = at once (the step
   position carries on: every track plays where the shared step counter says, in the new pattern). Song mode goes off. */
static void launch(int p, int how)
{
     bool run = playing || ext_playing;
    if (how == 1) {
        if (chain_n >= (int)sizeof chain) { status_brief("chain full"); return; }
        chain[chain_n++] = (uint8_t)p; queued_pat = -1;
        if (chain_n == 1) {                         /* the chain starts: at the next bar, or (stopped) right here */
            if (run) { chain_i = -1; chain_left = 0; } else { chain_i = 0; CURPAT = (uint8_t)p; chain_left = pat_bars(p); }
        }
    } else {
        chain_n = 0;
        if (run && how == 0) queued_pat = p == CURPAT ? -1 : p;
        else {
            if (run && CURPAT != p) { for (int rt = 0; rt < RT_TRACKS; rt++) if (held_notes[rt].n) play_release(&held_notes[rt], &OUT); batch_flush(); }
            CURPAT = (uint8_t)p; queued_pat = -1;
        }
    }
    touched_global(); dirty = true;
}
/* MUTE side buttons: button 1 recalls, button 2 saves the CURRENT pattern's
   mute state and the saved CC FADERS values. Fader definitions remain global. */
static void mute_snapshot_save(void)
{
    int p = CURPAT;
    G.mute_snapshot_pat[p] = G.pat_mute[p] ^ pend_flip[p];
    G.mute_snapshot_pattern_fad_n[p] = G.fad_n;
    for (int f = 0; f < G.fad_n; f++) { if (f < 32) G.mute_snapshot_pattern_fad_val[p][f] = fad_val_get(f); else G.mute_snapshot_pattern_fad_val_ext[p][f - 32] = fad_val_get(f); }
    G.mute_snapshot_pattern_valid |= UINT32_C(1) << p;
    touched_global();
    mute_snapshot_save_until = ms_ticks + 650u;
    status_brief("snapshot saved");
}
static void mute_snapshot_recall(void)
{
    int p = CURPAT;
    uint32_t bit = UINT32_C(1) << p;
    if (!(G.mute_snapshot_pattern_valid & bit)) { status_brief("no snapshot"); return; }

    /* Replace any pending mute target with this pattern's captured target. The
       normal MUTE scheduler applies it at the selected beat/bar/pattern boundary. */
    /* Classify the snapshot delta exactly like an exclusive queued MUTE switch:
       tracks that stop playing keep blinking in their column colour; destinations
       blink white until the selected quantisation boundary applies the snapshot. */
    mute_blink_mask[p] = 0; mute_white_mask[p] = 0;
    if (mutes_wait()) {
        uint64_t current = G.pat_mute[p];
        uint64_t target = G.mute_snapshot_pat[p];
        uint64_t change = current ^ target;
        pend_flip[p] = change;
        mute_blink_mask[p] = change & target;       /* newly muted: still playing until the cue */
        mute_white_mask[p] = change & ~target;      /* newly unmuted: queued destination */
        mute_snapshot_recall_pending = change != 0;
    } else {
        G.pat_mute[p] = G.mute_snapshot_pat[p];
        pend_flip[p] = 0;
        mute_snapshot_recall_pending = false;
        mute_snapshot_recall_until = ms_ticks + 450u;
    }
    pend_solo_set = false; pend_solo = 0;
    solo_v = 0; mom_v = 0;

    /* CC FADERS are global controls, but each pattern recalls its own saved positions. */
    int n = G.fad_n < G.mute_snapshot_pattern_fad_n[p] ? G.fad_n : G.mute_snapshot_pattern_fad_n[p];
    if (n > MAXFADERS) n = MAXFADERS;
    for (int f = 0; f < n; f++) {
        fad_val_set(f, f < 32 ? G.mute_snapshot_pattern_fad_val[p][f] : G.mute_snapshot_pattern_fad_val_ext[p][f - 32]);
        fader_send(f);
    }
    touched_global();
    dirty = true;
    status_brief("snapshot recalled");
}
static void mute_apply(uint32_t g)
{
    bool any_mutes = false;
    for (int p = 0; p < PATTERNS; p++) if (pend_flip[p]) { any_mutes = true; break; }
    if (!(any_mutes || pend_solo_set) || !mute_due_for_pattern(G.mute_timing % MT_N, g, CURPAT)) return;
    if (any_mutes) {
        for (int p = 0; p < PATTERNS; p++) if (pend_flip[p]) {
            G.pat_mute[p] ^= pend_flip[p];
            pend_flip[p] = 0;
            mute_blink_mask[p] = 0;
            mute_white_mask[p] = 0;
        }
        touched_global();
    }
    if (pend_solo_set) { solo_v = pend_solo; pend_solo_set = false; }
    if (mute_snapshot_recall_pending) { mute_snapshot_recall_pending = false; mute_snapshot_recall_until = ms_ticks + 450u; }
    dirty = true;
}

static void set_mode(int m)
{
    if (m == mode) return;
    if (m != MODE_MUTE) mute_cc_view = false;
    if (mode == MODE_STEP) trkvol_last = trkvol;    /* v0.49b: each mode button reopens the view it was left on */
    if (mode == MODE_MUTE && m != MODE_MUTE) {
        /* A held source is scoped to MUTE. Never let a mode change leave a latent copy armed. */
        mute_pat_pending = -1; mute_copy_pat_src = -1; mute_copy_pat_ms = 0;
        mute_copy_track_src = -1; mute_copy_track_src_pat = -1; mute_copy_track_dst_pat = -1;
        held_mute_track = -1; held_mute_used = false; held_mute_pending = false;
        mute_pat_recolour_used = false;
    }
    mode = m;
    if (m == MODE_FADER || m == MODE_UNI) perf_last = m;
    hold_clear();            /* a held step pad no longer means anything */
    pick_on = false;                                /* v0.48: nor does a DRUM / CHORD pick */
    row_consumed = 0;                               /* nor does a pending chord of row buttons */
    if (m != MODE_STEP) trkvol = false; else trkvol = trkvol_last;
    if (m != MODE_MUTE) mom_v = 0;                  /* v0.41: no track stays held through a mode change */
    if (m != MODE_UNI) { if (uni_ed || uni_copy_src >= 0 || uni_unsaved()) uni_edit_end(); uni_held = 0; uni_latch_off(-1); }   /* v0.31: latched notes end too */
    dirty = true;
}

/* PATTERN up / down (copy = ALT: duplicate the current pattern into the next / previous one). */
static void pattern_step(int dir, bool copy)
{
    if (!copy) chain_n = 0;                         /* v0.41: a pattern picked another way ends a chain */
    int base = queued_pat >= 0 ? queued_pat : CURPAT;
    int to = (base + (dir > 0 ? 1 : PATTERNS - 1)) % PATTERNS;
    if (copy) {
        cancel_save_of(KIND_PAT(to));
        if (!steps_copy_pattern(CURPAT, to)) { pool_full(); return; }
        G.pat_col[to] = (uint8_t)(pat_col_idx(CURPAT) + 1);   /* the copy takes the colour too */
        edited_pattern(to); edited_global();
     }
    if (playing || ext_playing) queued_pat = to;
    else { CURPAT = (uint8_t)to; queued_pat = -1; }
    dirty = true; touched_global();
}

/* A held step pad belongs to the step it was pressed on: if the view, page or pattern moves under
   it (scrolling, GRID, a bar-boundary pattern switch, the song), the hold is dropped, so its release
   or a knob can't edit some other step. */
static void check_hold(void)
{
    if (held_t >= 0 && (view_top != hold_view || page != hold_page || CURPAT != hold_pat)) {
        hold_clear(); dirty = true;
    }
}

/* Knob k turned v detents on a held step. T1-T24 have their dedicated 1A-1D / 2A-2D layout;
   M1-M8 retain the original melodic layout. Changes apply to every held step by the same relative amount.
   newest = the step the screen shows. 0 = unused, 1 = no change, 2 = changed. */
static int step_knob(int t, int s, int k, int v, bool newest)
{
    step_t sv;
    if (!steps_read(CURPAT, t, s, &sv)) return 0;
    uint8_t st = sv.b;
    if (!rt_track_is_melodic(t)) {                  /* T1-T32: drum step-edit layout */
        if (knob_page == 0) {
            if (k == 0) {                           /* 1A: velocity */
                int old = ctl_step_vel(LEVEL_VEL[st & 3], sv.vel);
                sv.vel = (uint8_t)ctl_vel_turn(old, v);
            } else if (k == 1) {                    /* 1B: condition */
                int c = cond_of(sv.cond) + v;
                c = c < 0 ? 0 : c > C_COUNT - 1 ? C_COUNT - 1 : c;
                sv.cond = (uint8_t)((sv.cond & 0xF0) | c);
            } else if (k == 2) {                    /* 1C: micro-timing */
                if (!step_nudge(&sv, v)) return 1;
            } else {                                /* 1D: gate length in whole grid steps */
                int n = sv.held ? (sv.held + 127) / 128 : 1;
                n += v;
                n = n < 1 ? 1 : n > ST_MAXSTEPS ? ST_MAXSTEPS : n;
                sv.held = (uint16_t)(n * 128);
                sv.cond &= 0x3F;                    /* explicit gate length replaces TIE / SLIDE */
            }
        } else {
            if (k == 0) {                           /* 2A: ratchet */
                int r = step_ratchet(st) + v;
                r = r < 1 ? 1 : r > 4 ? 4 : r;
                sv.b = (uint8_t)((st & ~0x30) | ((r - 1) << 4));
            } else if (k == 1) {                    /* 2B: probability (clockwise = more likely) */
                int pr = step_prob(st) - v;
                pr = pr < 0 ? 0 : pr > 3 ? 3 : pr;
                sv.b = (uint8_t)((st & ~0x0C) | (pr << 2));
            } else if (k == 3) {                    /* 2D: cycle normal -> TIE -> SLIDE */
                int hm = hold_of(sv.cond);
                int next = (hm + v) % 3;                      /* NONE -> TIE -> SLIDE -> NONE */
                if (next < 0) next += 3;
                sv.cond = (uint8_t)((sv.cond & 0x3F) | (next << 6));
                sv.held = 0;
            } else return 0;                        /* 2C intentionally unassigned for T tracks */
        }
    } else if (knob_page == 0 && rt_is_cc(t)) { /* M33-M56 CC tracks use the T-track step layout */
        if (k == 0) {
            int old = ctl_step_vel(LEVEL_VEL[st & 3], sv.vel);
            sv.vel = (uint8_t)ctl_vel_turn(old, v);  /* 1A: per-step CC value */
        } else if (k == 1) {
            int c = cond_of(sv.cond) + v;
            c = c < 0 ? 0 : c > C_COUNT - 1 ? C_COUNT - 1 : c;
            sv.cond = (uint8_t)((sv.cond & 0xF0) | c);
        } else if (k == 2) {
            if (!step_nudge(&sv, v)) return 1;
        } else {
            int n = sv.held ? (sv.held + 127) / 128 : 1;
            n += v; n = n < 1 ? 1 : n > ST_MAXSTEPS ? ST_MAXSTEPS : n;
            sv.held = (uint16_t)(n * 128);
            sv.cond &= 0x3F;
        }
    } else if (knob_page == 0) {                    /* M33-M56 melodic step layout */
        if (k == 0) { int r = step_ratchet(st) + v; r = r < 1 ? 1 : r > 4 ? 4 : r; sv.b = (uint8_t)((st & ~0x30) | ((r - 1) << 4)); }
        else if (k == 1) { int pr = step_prob(st) - v; pr = pr < 0 ? 0 : pr > 3 ? 3 : pr; sv.b = (uint8_t)((st & ~0x0C) | (pr << 2)); }
        else if (k == 2) {
            int old = melodic_note(sv.note);
            int n = old + v; n = n < 1 ? 1 : n > 127 ? 127 : n;
            if (n == old) return 1;
            sv.note = (uint8_t)n;
            if (newest) { m_cur[t - RT_DRUM_TRACKS] = sv.note; rt_audition(t, sv.note, ctl_step_vel(LEVEL_VEL[st & 3], sv.vel)); }
        } else if (!step_nudge(&sv, v)) return 1;
    } else {
        if (k == 0) { int c = cond_of(sv.cond) + v; c = c < 0 ? 0 : c > C_COUNT - 1 ? C_COUNT - 1 : c; sv.cond = (uint8_t)((sv.cond & 0xF0) | c); }
        else if (k == 1) {
            if (!*rt_track_lock_cc_p(t) && !rt_is_cc(t)) return 1;
            int l = sv.lock;
            /* CC lock storage is value + 1: 1 is an explicit MIDI CC value of 0,
               while 0 means no per-step lock. Start an unset lock at the track's
               neutral value (64), then allow either direction, including zero. */
            if (!l) l = 65 + (v > 0 ? v - 1 : v);
            else l += v;
            sv.lock = (uint8_t)(l < 1 ? 1 : l > 128 ? 128 : l);
        } else if (k == 2) {
            int ci = chord_index(sv.ch2, sv.ch3, sv.ch4);
            if (ci < 0) ci = 0;
            ci += v; ci = ci < 0 ? 0 : ci > NCHORDS - 1 ? NCHORDS - 1 : ci;
            sv.ch2 = CHORDS[ci].a; sv.ch3 = CHORDS[ci].b; sv.ch4 = CHORDS[ci].c;
        } else {
            int hm = hold_of(sv.cond), pos = hm == H_TIE ? 4 : hm == H_SLIDE ? 5 : GATE_RANK[st >> 6 & 3];
            pos += v; pos = pos < 0 ? 0 : pos > 5 ? 5 : pos;
            sv.held = 0;
            if (pos <= 3) { sv.b = (uint8_t)((st & ~0xC0) | (GATE_CODE[pos] << 6)); sv.cond &= 0x3F; }
            else sv.cond = (uint8_t)((sv.cond & 0x3F) | ((pos == 4 ? H_TIE : H_SLIDE) << 6));
        }
    }
    steps_write(CURPAT, t, s, &sv);                 /* a lit step changes in place: never needs room */
    return 2;
}

/* v0.40: SELECT turned d (ALT: x10) while steps are held = every held step's velocity, each by the same amount from
   where it was (a step on its level starts from the level's 60 / 100 / 127), kept to 1-127. */
static void step_vel_turn(int d)
{
    for (int i = 0; i < hold.n; i++) {
        step_t sv;
        if (!steps_read(CURPAT, hold.e[i].t, hold.e[i].s, &sv)) continue;
        int old = ctl_step_vel(LEVEL_VEL[sv.b & 3], sv.vel);
        sv.vel = (uint8_t)ctl_vel_turn(old, d);
        if (i == hold.n - 1 && old != sv.vel) rt_audition(hold.e[i].t, sv.note, sv.vel);
        steps_write(CURPAT, hold.e[i].t, hold.e[i].s, &sv);
    }
    ctl_hold_turned(&hold);
    edited_pattern(CURPAT);
}
/* SELECT on a held T1-T24 step moves that step horizontally, one grid cell per detent. */
static void step_move_held(int d)
{
    if (!d || !hold.n || rt_track_is_melodic(held_t)) return;
    int i = hold.n - 1, t = hold.e[i].t, from = hold.e[i].s;
    int len = rt_tlen(CURPAT, t), to = from + d, dir = d > 0 ? 1 : -1;
    if (to < 0 || to >= len) { status_brief("step edge"); return; }
    step_t sv, occupied;
    if (!steps_read(CURPAT, t, from, &sv)) return;
    /* Keep the originally held step as the edit target. Occupied cells are
       obstacles: skip over them to the next free cell, never swap identities. */
    while (to >= 0 && to < len && steps_read(CURPAT, t, to, &occupied)) to += dir;
    if (to < 0 || to >= len) { status_brief("step edge"); return; }
    if (!steps_write(CURPAT, t, to, &sv)) { pool_full(); return; }
    if (!steps_set(CURPAT, t, from, 0, 0)) {
        steps_set(CURPAT, t, to, 0, 0);
        pool_full(); return;
    }
    hold.e[i].s = (uint8_t)to;
    hold_sync();
    ctl_hold_turned(&hold);
    edited_pattern(CURPAT);
    dirty = true;
}

/* a live pad let go: end exactly the note it started, whatever the mode is now */
static void live_release(int pad)
{
    if (!live[pad].on) return;
    live[pad].on = false;
    dirty = true;
    rec_release((uint16_t)(pad + 1), us_now());     /* v0.49: a recorded note's length */
    if (live[pad].cc) {                             /* an MPC panel pad (off 0) / a UNIVERSAL CC hold pad: its off value */
        live[pad].cc = false;
        midi_send3((uint8_t)(0xB0 | live[pad].chan), live[pad].note, live[pad].off);
        return;
    }
    bool other = false;
    for (int q = 0; q < 64; q++)
        if (q != pad && live[q].on && !live[q].cc && live[q].chan == live[pad].chan && live[q].note == live[pad].note) other = true;
    if (!other) midi_send3((uint8_t)(0x80 | live[pad].chan), live[pad].note, 0);
}

/* v0.28 pad release hold-off (the owner: drum pads "retrigger too easily"). The pad contacts are only debounced for
   0.5 ms (two 2 kHz scans), so a hit that flickers as it lands or rolls off sent note-off + a fresh note-on = a
   second hit. Now a live pad's release waits until the pad has stayed up for PAD_HOLD_MS; back down sooner = the
   same hit, nothing sent. The press itself is still instant. Done here, not in the chain interrupt (TIM4). */
static const uint8_t PAD_HOLD_MS[6] = {0, 10, 20, 30, 40, 60};
#define PAD_HOLD_DEFAULT 2                          /* 20 ms */
static uint64_t up_wait;                            /* live pads let go whose release has not counted yet */
static uint32_t up_ms[64];                          /* when each of them went up */
static inline unsigned pad_hold_ms(void) { return PAD_HOLD_MS[G.pad_hold % 6]; }

static void pads_up_due(void)
{
    if (!up_wait) return;
    for (int pad = 0; pad < 64; pad++)
        if ((up_wait >> pad & 1) && ms_ticks - up_ms[pad] >= pad_hold_ms()) {
            up_wait &= ~((uint64_t)1 << pad);
            live_release(pad);
        }
}

/* a knob function's name, and the menu's list of them (swing, tempo, pad velocity, CC 1-127) *//* a knob function's name, and the menu's list of them (swing, tempo, pad velocity, CC 1-127) */
static void kb_fn_name(char *o, int f)
{
    if (f == KB_SWING) cat(o, "swing"); else if (f == KB_TEMPO) cat(o, "tempo"); else if (f == KB_PADVEL) cat(o, "pad velocity");
    else { o = cat(o, "CC "); cat_int(o, f); }
}
/* the list: swing, tempo, pad velocity, CC 1 .. CC 127 */
static void kb_fn_step(int c, int b, int k, int d, int big)
{
    int f = kb_fn(c, b, k), i = f == KB_SWING ? 0 : f == KB_TEMPO ? 1 : f == KB_PADVEL ? 2 : f + 2;
    i += d > 0 ? (i >= 3 ? big : 1) : (i > 3 ? -big : -1);
    i = i < 0 ? 0 : i > 129 ? 129 : i;
    *kc_fn(c, b, k) = (uint8_t)(i == 0 ? KB_SWING : i == 1 ? KB_TEMPO : i == 2 ? KB_PADVEL : i - 2);
    edited_global();
}

/* Clamp the whole gesture to the least available travel. A step at the
   boundary must not flatten the timing differences between the other hits. */
static void row_nudge_rt(int p, int rt, int d)
{
    if (rt < 0 || rt >= RT_TRACKS) return;
    step_t v;
    bool any = false;
    for (int s = 0; s < ST_MAXSTEPS; s++) {
        if (!steps_read(p, rt, s, &v)) continue;
        any = true;
        int old = step_offset(&v);
        if (!step_nudge(&v, d)) return;
        d = step_offset(&v) - old;
    }
    if (!any) return;
    for (int s = 0; s < ST_MAXSTEPS; s++)
        if (steps_read(p, rt, s, &v) && step_nudge(&v, d)) steps_write(p, rt, s, &v);
    row_delta += d;
    edited_pattern(p);
}

/* Clear every step on one storage-native track without changing its length. */
static void row_clear_rt(int p, int rt)
{
    static char msg[16];
    if (rt < 0 || rt >= RT_TRACKS) return;
    if (held_notes[rt].n) { play_release(&held_notes[rt], &OUT); batch_flush(); }
    for (int s = 0; s < ST_MAXSTEPS; s++) if (steps_get(p, rt, s) & 3) steps_set(p, rt, s, 0, 0);
    edited_pattern(p);
    char *o = cat(msg, track_name_rt(rt)); cat(o, " cleared");
    status_brief(msg);
}

static void __attribute__((noinline)) handle_events(uint32_t now)
{
    static bool knob_key;                       /* KNOB MODE tap is resolved on release; a held step uses it for the page */
    rin_tick(&rin, ms_ticks);                       /* v0.31r: the host's remote input went quiet: its held inputs are released (events below) */
    check_hold();
    pads_up_due();
    /* v0.29c: a knob turned while a row button is held counts as "turned" BEFORE the events below, which can include that
       button's release. The knob loop runs after the events, so a turn right before letting go used to look like a plain tap
       and muted the track (the owner, 2026-10-25). */
    if (row_clear_ok() && fire_encoder_pending()) held_row_turned = true;
    if (held_row >= 0) for (int k = 0; k < 4; k++) if (fire_knob_pending(k)) held_row_turned = true;
    /* v0.49a (public issue 6): held long without a turn = a look at its settings, not a mute tap / a step erased */
    if (held_row >= 0 && ctl_held_long(held_row_ms, ms_ticks)) held_row_turned = true;
    ctl_hold_age(&hold, ms_ticks);
    /* v0.40: the same for held steps (a turn right before letting go must not read as a tap and erase them) */
    if (hold.n && held_row < 0 && (fire_knob_pending(0) || fire_knob_pending(1) || fire_knob_pending(2) || fire_knob_pending(3) || fire_encoder_pending()))
        ctl_hold_turned(&hold);
    int e;
    while ((e = fire_event()) >= 0) {
        int idx = e & 0x7F;
        bool down = e & 0x80;
        int pad = pad_of_input(idx);
        if (patch_view) {
            if (pad >= 0) {
                if (!down && held_mute_track == patch_target_track) {
                    held_mute_track = -1; held_mute_used = false; held_mute_pending = false;
                }
                continue;
            }
            if (idx == IN_SELECT && down) {
                patch_view = false; patch_target_track = -1;
                status_brief("patches closed"); dirty = true;
            }
            continue;
        }
        if (pad >= 0 && (up_wait >> pad & 1)) {     /* a pad inside its release hold-off */
            if (down) up_wait &= ~((uint64_t)1 << pad);   /* back down: the same hit goes on, nothing sent */
            else up_ms[pad] = ms_ticks;
            continue;
        }
        if (down && overlay_event(idx, pad)) continue;   /* the menu, or lights showing: BROWSER, and the wake-up touch */
        if (pad >= 0 && !down && live[pad].on) {    /* a live pad let go: its release counts once it stays up (above) */
            if (pad_hold_ms()) { up_wait |= (uint64_t)1 << pad; up_ms[pad] = ms_ticks; }
            else live_release(pad);
            continue;
        }
         if (pad >= 0 && picker_on()) {              /* the pattern picker: tap a pattern (top two rows) */
            if (!down) continue;
            if (pad >= 32) continue;
            int p = pad;                            /* row 0 = 1-16, row 1 = 17-32 */
            picker_sel = p; picker_used = true; chain_n = 0;   /* (v0.41: ends a chain) */
            if (playing || ext_playing) queued_pat = p == CURPAT ? -1 : p;
            else { CURPAT = (uint8_t)p; queued_pat = -1; }
            touched_global();
            dirty = true;
            continue;
        }
        if (pad >= 0 && mode == MODE_STEP && trkvol) {   /* tap a column: that track's volume (0 left .. full right) */
            if (down) rt_trk_level_set(step_view_track(pad / 16), ctl_trk_pad_level(pad % 16));
            continue;
        }
        /* MUTE: hold the third row button and tap a track to focus its STEP lane. */
        if (pad >= 0 && down && mode == MODE_MUTE && fire_held(IN_ROW3)) {
            int display = mute56_track_pad(pad / 16, pad % 16);
            if (display >= 0) {
                int rt = mute56_track_id(display);
                mode = MODE_STEP;
                trkvol = false;
                view_top = (rt / VIEW_ROWS) * VIEW_ROWS;
                status_brief("STEP focus");
                mute_pat_pending = -1; mute_copy_pat_src = -1;
                held_mute_track = -1; held_mute_used = false; held_mute_pending = false;
                dirty = true;
                continue;
            }
        }
        if (pad >= 0 && mode == MODE_DRUM) {
            if (down) {
                unsigned part = (unsigned)(pad % 16);
                unsigned physical_row = (unsigned)(pad / 16);
                sonicell_route_t route = (sonicell_route_t)(physical_row == 0 ? SONICELL_ROUTE_LR : 4u - physical_row);
                if (sonicell_part_route_set(G.sonicell_part_route, part, route)) {
                    edited_global();
                    uint8_t route_sysex[SONICELL_PART_ROUTE_MAX];
                    size_t route_n = sonicell_part_route_build(route_sysex, sizeof route_sysex,
                                                                0x10u, part, route);
                    if (route_n) midi_sendn(route_sysex, (int)route_n);
                    char *o = cat(status_line, "Part "); o = cat_int(o, (int)part + 1);
                    o = cat(o, " -> ");
                    static const char *const names[SONICELL_ROUTE_COUNT] = {"L/R", "MFX1", "MFX2", "MFX3"};
                    cat(o, names[route]);
                    dirty = true;
                }
            }
            continue;
        }
        if (pad >= 0 && mode == MODE_DRUM) {
            /* 4x16 routing matrix: top row L/R, then MFX3, MFX2, MFX1. */
            if (down) {
                unsigned physical_row = (unsigned)pad / 16u;
                unsigned part = (unsigned)pad % 16u;
                sonicell_route_t route = physical_row == 0u ? SONICELL_ROUTE_LR : (sonicell_route_t)(4u - physical_row);
                if (sonicell_part_route_set(G.sonicell_part_route, part, route)) {
                    uint8_t message[SONICELL_PART_ROUTE_MAX];
                    size_t message_len = sonicell_part_route_build(message, sizeof message, 0x10u, part, route);
                    if (message_len) midi_sendn(message, (int)message_len);
                    edited_global();
                    dirty = true;
                }
            }
            continue;
        }
        if (pad >= 0 && mode == MODE_MUTE) {
            int r = pad / 16, c = pad % 16, display = mute56_track_pad(r, c), p = mute56_pattern_slot(r, c);
            if (p >= 0) p += mute_pat_page * 8;
            if (!down) {
                if (p >= 0 && mute_pat_pending == p) {
                    if (!mute_pat_recolour_used) {
                        if (!ctl_held_long(mute_copy_pat_ms, ms_ticks)) launch(p, mute_pat_action);
                    }
                    mute_pat_pending = -1; mute_copy_pat_ms = 0; mute_pat_recolour_used = false; dirty = true; continue;
                }
                if (display >= 0 && held_mute_track == mute56_track_id(display)) {
                    int legacy = rt_legacy_engine_track(held_mute_track);
                    if (!held_mute_used && legacy >= 0 && (mom_v >> legacy & 1)) { mom_v &= ~(UINT64_C(1) << legacy); dirty = true; }
                    if (held_mute_pending && !held_mute_used && !ctl_held_long(held_mute_ms, ms_ticks)) {
                        uint64_t stack = 0; for (int u = 0; u < RT_TRACKS; u++) if (stack56_get(G.mgrp, u)) stack |= UINT64_C(1) << u;
                        mute_trigger_rt(held_mute_track);
                    }
                    held_mute_track = -1; held_mute_used = false; held_mute_pending = false;
                    continue;
                }
                /* a track held during a solo: back out when let go */
                if (display >= 0) { int legacy = rt_legacy_engine_track(mute56_track_id(display)); if (legacy >= 0 && (mom_v >> legacy & 1)) { mom_v &= ~(UINT64_C(1) << legacy); dirty = true; } }
                continue;
            }
            if (p >= 0) {
                if (held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks) && !held_mute_used) {
                    mute_copy_track_src = held_mute_track;
                    mute_copy_track_src_pat = CURPAT;
                    mute_copy_track_dst_pat = p;
                    held_mute_used = true;
                    mute_pat_pending = -1;
                    /* Open the destination pattern immediately. The source identity is
                       latched separately, so its pad can now be released before choosing
                       the destination track. */
                    CURPAT = (uint8_t)p;
                    queued_pat = -1;
                    touched_global();
                    dirty = true;
                    continue;
                }
                if (mute_pat_pending >= 0 && mute_pat_pending != p && ctl_held_long(mute_copy_pat_ms, ms_ticks)) {
                    mute_copy_pat_src = mute_pat_pending; mute_pat_pending = -1;
                }
                if (mute_copy_pat_src >= 0) {
                    int src = mute_copy_pat_src;
                    mute_copy_pat_src = -1; mute_pat_pending = -1; mute_copy_pat_ms = 0;
                    mute_pat_recolour_used = false;
                    if (src != p) {
                        cancel_save_of(KIND_PAT(p));
                        if (steps_copy_pattern(src, p)) {
                            G.pat_col[p] = (uint8_t)(pat_col_idx(src) + 1);
                            /* Pattern duplication includes its MUTE state, not just MIDI data. */
                            G.pat_mute[p] = G.pat_mute[src];
                            pend_flip[p] = 0;
                            mute_blink_mask[p] = 0;
                            mute_white_mask[p] = 0;
                            edited_pattern(p); edited_global();
                            status_brief("pattern copied");
                        } else pool_full();
                    } else status_brief("copy cancelled");
                    dirty = true; continue;
                }
                if (fire_held(IN_SHIFT) && fire_held(IN_ALT)) { /* delete the selected pattern */
                    cancel_save_of(KIND_PAT(p));
                    steps_clear_pattern(p);
                    G.pat_col[p] = 0;                   /* deleted patterns return to the unassigned empty/white state */
                    for (int rt = 0; rt < RT_TRACKS; rt++) steps_len[p][rt] = 0;
                    edited_pattern(p);
                    if (queued_pat == p) queued_pat = -1;
                    if (CURPAT == p) { CURPAT = 0; queued_pat = -1; }
                    chain_n = 0;
                    status_brief("pattern cleared");
                    dirty = true;
                    continue;
                }
                bool ch = fire_held(IN_PATSONG);
                if (ch) ps_used = true;
                mute_pat_pending = p; mute_copy_pat_ms = ms_ticks; mute_pat_recolour_used = false;
                mute_pat_action = (uint8_t)(ch ? 1 : fire_held(IN_ALT) ? 2 : 0);
                continue;
            }
            if (display < 0) continue;
            int t = mute56_track_id(display);
            if (mute_copy_track_src >= 0 && mute_copy_track_dst_pat >= 0) {
                int src = mute_copy_track_src, srcp = mute_copy_track_src_pat, dstp = mute_copy_track_dst_pat;
                /* Consume the gesture before touching the sparse pool. A failed copy
                   must not leave a stale source armed for the next pad press. */
                mute_copy_track_src = mute_copy_track_src_pat = mute_copy_track_dst_pat = -1;
                held_mute_track = -1; held_mute_used = false; held_mute_pending = false;
                cancel_save_of(KIND_PAT(dstp));
                if (copy_track_runtime(srcp, src, dstp, t)) {
                    edited_pattern(dstp); status_brief("track copied to pattern");
                } else pool_full();
                dirty = true; continue;
            }
            if (held_mute_track >= 0 && held_mute_track != t && ctl_held_long(held_mute_ms, ms_ticks)) mute_copy_track_src = held_mute_track;
            if (mute_copy_track_src >= 0 && mute_copy_track_src != t) {
                int src = mute_copy_track_src;
                /* Consume and clear the source latch first; the next gesture always
                   starts clean, whether the sparse copy succeeds or runs out of pool. */
                mute_copy_track_src = -1;
                held_mute_track = -1; held_mute_used = false; held_mute_pending = false;
                if (copy_track_runtime(CURPAT, src, CURPAT, t)) {
                    edited_pattern(CURPAT); status_brief("track copied");
                } else pool_full();
                dirty = true; continue;
            }
            if (fire_held(IN_SHIFT) && fire_held(IN_ALT)) {
                held_mute_track = t; held_mute_used = true; held_mute_pending = false;
                for (int s = 0; s < ST_MAXSTEPS; s++) steps_set_byte(CURPAT, t, s, 0);
                steps_len[CURPAT][t] = 0; edited_pattern(CURPAT); dirty = true; continue;
            }
            if (fire_held(IN_REC)) { rec_arm = rec_arm_before_key; armed_track = armed_track == t ? -1 : t; held_mute_track = t; held_mute_used = true; dirty = true; continue; }
            held_mute_track = t; held_mute_used = false; held_mute_ms = ms_ticks;
            pat_live_cc = -1;
            int legacy = rt_legacy_engine_track(t);
            uint64_t sv = solo_next(), b = legacy >= 0 ? UINT64_C(1) << legacy : 0;
            if (fire_held(IN_ALT)) { stack56_set(G.mgrp, t, !stack56_get(G.mgrp, t)); edited_global(); status_brief(stack56_get(G.mgrp, t) ? "STACK on" : "STACK off"); }
            else if (fire_held(IN_SHIFT) && legacy >= 0) solo_to(!sv ? b : (sv & b) ? 0 : sv | b);
            else if (legacy >= 0 && (sv & b)) solo_to(sv & ~b);
            else if (sv && legacy >= 0) mom_v |= b;
            else { held_mute_pending = true; }       /* defer plain mute until release so hold + GRID can claim the gesture */
            dirty = true;
            continue;
        }
        if (pad >= 0 && mode == MODE_UNI) {         /* v0.31 UNIVERSAL: the page's pads (a live pad's release was handled above) */
            uint64_t bit = (uint64_t)1 << pad;
            if (!down) { uni_held &= ~bit; dirty = true; continue; }
            int pg = G.uni_page;
            if (fire_held(UNI_EDIT_BTN)) {                  /* ALT held (v0.42: or PATTERN/SONG mapping): edit */
                int src = uni_copy_src;
                if (src >= 0 && src != pad && fire_held(pad_of_input(src))) {   /* ALT + hold A, tap B: B = A (pad_of_input is its own inverse) */
                    const uint8_t *se = uni_entry(pg, uni_pad_key(src, uni_ed_layer));
                    uint8_t e[UNI_ENT] = {0};
                    if (se) { memcpy(e, se, UNI_ENT); e[0] = (uint8_t)pad; }
                    if (uni_set(pg, uni_pad_key(pad, uni_ed_layer), e, !se)) { char *o = cat(status_line, "copy > "); o = cat_int(o, pad / 16 + 1); o = cat(o, "-"); cat_int(o, pad % 16 + 1); }
                    dirty = true;
                    continue;
                }
                uni_ed = 1; uni_ed_idx = pad; uni_ed_layer = fire_held(UNI_LAYER_BTN) ? UL_SHIFT : UL_BASE; uni_ed_kpage = 0;
                uni_copy_src = pad;                 /* (and it plays below, so you hear what it does) */
            }
            int ly = fire_held(UNI_LAYER_BTN) ? UL_SHIFT : UL_BASE;
            uni_pad_t p;
            if (!uni_pad_get(pg, pad, &ly, &p)) { dirty = true; continue; }
            uint8_t m[3], tg = (uint8_t)(uni_tog[pg][ly] >> pad & 1);
            if (p.type == UT_LATCH) {               /* a note latch: on, or exactly the note it sent off (uni_latch_press) */
                int nl = uni_latch_press(uni_lat, uni_pad_key(pad, ly), p, m);
                if (!nl) cat(status_line, "16 latched");
                midi_sendn(m, nl);
                uni_held |= bit;
                dirty = true;
                continue;
            }
            int n, rel = uni_press(p, &tg, m, &n);
            uni_tog[pg][ly] = (uni_tog[pg][ly] & ~bit) | ((uint64_t)tg << pad);
            midi_sendn(m, n);
            if (rel != UREL_NONE) {                 /* a note / CC hold: its release ends it (live_release), whatever happens meanwhile */
                live[pad].note = p.num; live[pad].chan = p.ch;
                live[pad].cc = rel == UREL_CC; live[pad].off = p.off; live[pad].on = true;
            } else uni_held |= bit;
            dirty = true;
            continue;
        }
        if (pad >= 0 && fader_mode()) {             /* tap a column: that fader's level (0 left .. 127 right) */
            if (!down) continue;
            fset_t s = fset();
            int f = *s.top + pad / 16;
            if (f < s.n) fader_set(f, ((pad % 16) * 127 + 7) / 15);
            continue;
        }
        if (pad >= 0) {
            int r = pad / 16, c = pad % 16, t = step_view_track(r), s = page * PAGE + c;
            uint8_t st = steps_get(CURPAT, t, s);
            if (!down) {                            /* release: a lit step tapped (not edited) turns off */
                check_hold();
                int rt, rs, tap = ctl_hold_release(&hold, pad, &rt, &rs);   /* v0.40: any held pad, not only the newest */
                if (tap == 1) { steps_set(CURPAT, rt, rs, 0, 0); edited_pattern(CURPAT); }
                if (tap >= 0) { hold_sync(); dirty = true; }
                continue;
            }
            if (fire_held(IN_ALT)) {                /* ALT + pad: track length */
                steps_len[CURPAT][t] = (uint8_t)(s + 1);
                char *o = cat(status_line, "len "); cat_int(o, s + 1);
            } else if (s >= step_view_len(CURPAT, t)) {
                continue;                           /* past the track's end */
            } else if (fire_held(IN_SHIFT)) {       /* SHIFT + pad: velocity tier, lit steps only (v0.40: drops a SELECT velocity) */
                int lv = st & 3;
                if (lv == LV_OFF) continue;
                step_t sv; steps_read(CURPAT, t, s, &sv);
                sv.b = (uint8_t)((st & ~3) | (lv == LV_ACCENT ? LV_SOFT : lv == LV_SOFT ? LV_NORMAL : LV_ACCENT)); sv.vel = 0;
                steps_write(CURPAT, t, s, &sv);
                rt_audition(t, sv.note, LEVEL_VEL[sv.b & 3]);
            } else {                                /* plain: unlit -> on now; lit -> off on release (unless edited) */
                check_hold();                       /* a hold from another view / page is already dropped */
                bool was_lit = (st & 3) != LV_OFF;
                if (!was_lit && !steps_set(CURPAT, t, s, accent_on ? LV_ACCENT : LV_NORMAL, rt_track_is_melodic(t) ? m_cur[t - RT_DRUM_TRACKS] : 0)) { pool_full(); continue; }   /* v0.45: accent mode = an accent */
                if (!was_lit) rt_audition(t, rt_track_is_melodic(t) ? m_cur[t - RT_DRUM_TRACKS] : 0, LEVEL_VEL[accent_on ? LV_ACCENT : LV_NORMAL]);
                int hi = ctl_hold_add(&hold, pad, t, s, was_lit);
                if (hi >= 0) {                      /* v0.40: joins the pads already held (all full: lit, not held) */
                    hold.e[hi].at = ms_ticks;       /* v0.49a: held CTL_TAP_MS = a look, its release keeps the step */
                    hold_view = view_top; hold_page = page; hold_pat = CURPAT;
                    hold_sync();
                }
                if (was_lit) { dirty = true; continue; }
            }
            dirty = true; edited_pattern(CURPAT);
            continue;
        }
        int row = -1;
        for (int r = 0; r < VIEW_ROWS; r++) if (idx == IN_ROWBTN[r]) row = r;
        if (row >= 0 && mode == MODE_DRUM) {
            if (down && sonicell_section_select(&sonicell_selected_section, (unsigned)row)) {
                static const char *const section_names[SONICELL_SECTION_COUNT] = {"MFX1", "MFX2", "MFX3", "Chorus"};
                char *o = cat(status_line, "Focus: "); cat(o, section_names[sonicell_selected_section]);
                sonicell_effect_param_request_bank(sonicell_selected_section);
                dirty = true;
            }
            continue;
        }
        if (row >= 0 && !down && ubr[row].on) uni_btn_off(row);   /* v0.49: a held UNIVERSAL button ends wherever its release lands */
        if (row >= 0 && mode == MODE_UNI) { uni_button(row, down); continue; }   /* v0.49 (a tester's ask): mappable, like pads */
        if (row >= 0 && mode == MODE_FADER) {       /* hold = set it up (knobs), tap = add (empty row), SHIFT + tap = remove */
            if (down) { held_row = row; held_row_t = fad_top + row; held_row_turned = false; held_row_ms = ms_ticks; }
            else if (held_row == row) {
                int f = held_row_t;
                if (!held_row_turned) {
                    if (fire_held(IN_SHIFT)) fader_remove(f);
                    else if (f == G.fad_n) { fader_add(); scroll_faders(1); }   /* keep the next "+" in view */
                    else if (f < G.fad_n) fader_send(f);   /* tap: send its level again */
                }
                held_row = -1;
            }
            dirty = true;
            continue;
        }
        if (row >= 0 && mode == MODE_MUTE) {        /* row 1 = recall snapshot; row 2 = save snapshot; row 4 = timing */
            if (!down) continue;
            if (row == 0) mute_snapshot_recall();
            else if (row == 1) mute_snapshot_save();
            else if (row == 3) { G.mute_timing = (uint8_t)((G.mute_timing + 1) % MT_N); touched_global(); }
            dirty = true;
            continue;
        }
        if (row >= 0 && mode == MODE_STEP && (fire_held(IN_REC) || arm_row_gesture == row)) {
            if (down) { rec_arm = rec_arm_before_key; int rt = step_view_track(row); armed_track = armed_track == rt ? -1 : rt; arm_row_gesture = row; held_row = row; held_row_t = rt; held_row_turned = true; }
            else if (arm_row_gesture == row) { held_row = -1; held_row_t = -1; arm_row_gesture = -1; }
            dirty = true;
            continue;
        }
        if (row >= 0) {                             /* hold = track settings, tap = mute; rows can be pressed together */
            int turned = held_row_turned;
            if (down) {
                int m = ctl_row_press(&held_row, &turned, &row_consumed, row);
                held_row_turned = turned; held_row_ms = ms_ticks;
                if (m >= 0) { int rt = row_trk[m]; if (mode == MODE_STEP) step_row_mute_or_solo(rt, fire_held(IN_SHIFT)); else if (fire_held(IN_SHIFT)) solo_to(solo_next() ^ (UINT64_C(1) << rt)); else rt_mute_flip(rt); }   /* a row another one landed on: its tap counts now */
                row_knob4 = ROW_IDLE; row_delta = 0;
                held_row_t = mode == MODE_STEP ? step_view_track(row) : vtrack(view_top + row); row_trk[row] = held_row_t;
            } else if (ctl_row_release(&held_row, &turned, &row_consumed, row)) {   /* a tap: mute; v0.40 SHIFT + tap = solo */
                if (mode == MODE_STEP) step_row_mute_or_solo(row_trk[row], fire_held(IN_SHIFT)); else if (fire_held(IN_SHIFT)) solo_to(solo_next() ^ (UINT64_C(1) << row_trk[row])); else mute_flip(row_trk[row]);
            }
            dirty = true;
            continue;
        }
        if (!down && idx == pat_btn) {              /* PATTERN let go: if the picker wasn't used, it was a plain up / down */
            pat_btn = -1;
            if (!picker_used) pattern_step(idx == IN_PAT_UP ? 1 : -1, false);
            dirty = true;
            continue;
        }
        if (!down && idx == IN_KNOBMODE && knob_key) {   /* KNOB MODE tap = next bank, or MUTE's CC monitor */
            knob_key = false;
            if (mode == MODE_MUTE) mute_cc_view = !mute_cc_view;
            else if (mode == MODE_DRUM) {
                unsigned section=(unsigned)sonicell_section_get(sonicell_selected_section);
                sonicell_effect_param_banks[section]=(uint8_t)((sonicell_effect_param_banks[section]+1u)%SONICELL_EFFECT_PARAM_BANKS);
                sonicell_effect_param_request_bank(section);
                char *ko=cat(status_line,"Effect bank "); cat_int(ko,sonicell_effect_param_banks[section]+1u);
            }
            else if (mode == MODE_UNI && uni_ed == 1) uni_ed_kpage ^= 1;   /* v0.31: editing a pad: its knob page 1 / 2 */
            else if (mode == MODE_UNI) { G.uni_bank = (uint8_t)((G.uni_bank + 1) & 3); touched_global(); char *ko = cat(status_line, "knobs "); cat_int(ko, G.uni_bank + 1); }
            else { uint8_t *kb = kc_bank(kctx()); int maxb = kctx() == KC_PATTERN ? (G.pat_knob_banks ? G.pat_knob_banks : 2) : 4; *kb = (uint8_t)((*kb + 1) % maxb); touched_global(); char *ko = cat(status_line, "knobs "); cat_int(ko, *kb + 1);
                   if (kctx() == KC_STEP && !fader_mode()) bank_view_apply(); }   /* v0.47 STEP's banks: the tracks it was on */
            dirty = true;
            continue;
        }
        if (!down && idx == IN_PERFORM && ms_ticks - perform_down_ms < 300) {   /* a tap: switch between the last FADERS / UNIVERSAL views */
            int to = uni_perform_next(mode, perf_last, MODE_FADER, MODE_UNI);
            set_mode(to);
        }
        if (!down && idx == UNI_EDIT_BTN && mode == MODE_UNI) uni_edit_end();   /* v0.31: ALT let go = the edit is done */
        if (!down && idx == IN_STEP) {              /* v0.47: a plain tap on the steps = the track volume faders, and back */
            if (step_down && !step_used && mode == MODE_STEP && !picker_on()) { trkvol = !trkvol; hold_clear(); }   /* a held step means nothing in the other view */
            step_down = false; dirty = true;
            continue;
        }
        if (!down && idx == IN_PATSONG) {
            ps_down = false; dirty = true;
            continue;
        }
        if (!down) { if (idx == IN_SHIFT || idx == IN_ALT || idx == IN_PERFORM || idx == IN_PATSONG) dirty = true; continue; }
        switch (idx) {
        case IN_PLAY:
            if (fire_held(IN_SHIFT)) {
                clock_out_toggle();
                break;
            }
            if (ext_clock) break;
            if (playing || count_in_active) stop(false);
            else if (rec_arm) {
                count_in_active = true;
                count_in_start_us = now;
                count_in_beat_us = 60000000u / (BPM ? BPM : 120);
                status_brief("REC IN 3");
                dirty = true;
            } else start(now);
            break;
        case IN_STOP:
            stop(true); break;
        case IN_PATSONG:                            /* MUTE-mode pattern launcher; holding while tapping patterns builds a chain. */
            if (fire_held(IN_SHIFT)) {
                /* SHIFT is intentionally a no-op here: Song mode has been retired. */
            } else {
                if (mode != MODE_MUTE) set_mode(MODE_MUTE);
                ps_down = true; ps_used = true;
            }
            dirty = true;
            break;
        case IN_STEP:                               /* v0.23: pressed again while on the steps = the track volume faders, and back */
            if (fire_held(IN_SHIFT)) { accent_on = !accent_on; status_brief(accent_on ? "accent on" : "accent off"); break; }   /* v0.45: SHIFT + STEP = accent mode */
            if (fire_held(IN_ALT)) { tap_tempo(); break; }   /* v0.24: ALT + STEP = tap tempo (a plain STEP is unchanged) */
            step_down = true;                       /* v0.47: held + SELECT = 4 tracks a click / push = jump; the flip waits for the release */
             step_used = !(mode == MODE_STEP && !picker_on());
            if (step_used) set_mode(MODE_STEP);     /* from elsewhere: the steps at once (holding it still jumps) */
            break;
        case IN_NOTE:                               /* NOTE/CHORD live modes removed to recover firmware flash */
            break;
        case IN_DRUM:
            if (fire_held(IN_SHIFT)) tap_tempo();
            else set_mode(mode == MODE_DRUM ? MODE_STEP : MODE_DRUM);
            break;
        case IN_REC:
            rec_arm_before_key = rec_arm;                 /* REC + track pad/row is a modifier gesture, not a REC toggle */
            rec_arm = !rec_arm; dirty = true; break;
        case IN_GRID_L:
        case IN_GRID_R:
            if (mode == MODE_STEP && held_row >= 0 && row_clear_ok()) {
                rt_track_length_step(held_row_t, idx == IN_GRID_R ? 1 : -1);
                held_row_turned = true;
            } else if (mode == MODE_MUTE && held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks)) {
                held_mute_used = true;
                rt_track_length_step(held_mute_track, idx == IN_GRID_R ? 1 : -1);
            } else if (mode == MODE_MUTE && fire_held(IN_ALT)) {
                int next = (int)mute_pat_page + (idx == IN_GRID_R ? 1 : -1);
                if (next < 0) next = 0;
                if (next > 3) next = 3;
                mute_pat_page = (uint8_t)next;
                dirty = true;
            } else if (mode == MODE_MUTE) {
                int last_bar = pat_bars(CURPAT) - 1;
                if (last_bar < 0) last_bar = 0;
                int next = (int)play_start_page + (idx == IN_GRID_R ? 1 : -1);
                if (next < 0) next = 0;
                if (next > last_bar) next = last_bar;
                play_start_page = (uint8_t)next;
                dirty = true;
            } else if (mode == MODE_UNI) {           /* v0.31: page 1-8 (an edit under way ends first) */
                int np = G.uni_page + (idx == IN_GRID_R ? 1 : -1);
                if (np >= 0 && np < UNI_PAGES) { if (uni_ed || uni_copy_src >= 0) uni_edit_end(); uni_latch_off(-1); G.uni_page = (uint8_t)np; touched_global(); pop_kind = 3; pop_ms = ms_ticks; }
            } else if (mode == MODE_STEP) {
                if (idx == IN_GRID_L && page > 0) page--;
                if (idx == IN_GRID_R && page < PAGES - 1) page++;
            }
            dirty = true;
            break;
        case IN_PAT_UP:
        case IN_PAT_DN:
            if (mode == MODE_STEP && row_clear_ok() && held_row_t >= 0 && !rt_track_is_melodic(held_row_t)) {
                int n = (int)rt_note(held_row_t) + (idx == IN_PAT_UP ? 1 : -1);
                if (n < 1) n = 1;
                if (n > 127) n = 127;
                if (n != rt_note(held_row_t)) { rt_set_track_note(held_row_t, (uint8_t)n); edited_global(); }
                held_row_turned = true; dirty = true; break;
            }
            if (mode == MODE_MUTE && held_mute_track >= 0 && !rt_track_is_melodic(held_mute_track) &&
                ctl_held_long(held_mute_ms, ms_ticks)) {
                int rt = held_mute_track;
                int n = (int)rt_note(rt) + (idx == IN_PAT_UP ? 1 : -1);
                if (n < 1) n = 1;
                if (n > 127) n = 127;
                if (n != rt_note(rt)) { rt_set_track_note(rt, (uint8_t)n); edited_global(); }
                held_mute_used = true; dirty = true; break;
            }
            if (fire_held(IN_SHIFT)) {              /* SHIFT + PATTERN: scroll tracks a page */
                scroll_tracks(idx == IN_PAT_UP ? -VIEW_ROWS : VIEW_ROWS);
                break;
            }
            if (fire_held(IN_ALT)) { pattern_step(idx == IN_PAT_UP ? 1 : -1, true); break; }   /* ALT: copy, at once */
            pat_btn = idx; picker_used = false; pat_down_ms = ms_ticks;   /* hold = the picker; a quick press steps on release */
            picker_sel = CURPAT;
            dirty = true;
            break;
        case IN_PERFORM: perform_down_ms = ms_ticks; dirty = true; break;
        case IN_SELECT:                             /* v0.48: a push ends an ALT + tap pick (DRUM / CHORD); v0.47 STEP held: jump */
            if (pick_on) { pick_on = false; status_brief("done"); dirty = true; }
            else if (mode == MODE_MUTE) {
                int rt = armed_track >= 0 && armed_track < RT_TRACKS ? armed_track :
                         held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks) ? held_mute_track : -1;
                if (rt >= 0) {
                    patch_view = true; patch_target_track = rt; patch_rhythm_active = false;
                    patch_synth_sel = 0; patch_index = 1;
                    if (held_mute_track == rt) { held_mute_used = true; held_mute_pending = false; }
                    dirty = true;
                }
            }
            else if (step_mod() && !fader_mode()) { jump_tracks(); step_used = true; }
            else if (mode == MODE_STEP && !trkvol && !picker_on()) {
                audition_on = !audition_on;
                status_brief(audition_on ? "Audition ON" : "Audition OFF");
            }
            break;
        case IN_ALT:                                /* v0.40f: a row button held (ALT blinking): clear that row's track */
            if (row_clear_ok()) { row_clear_rt(CURPAT, held_row_t); held_row_turned = true; }   /* turned: letting go is not a mute tap */
            dirty = true; break;
        case IN_SHIFT: dirty = true; break;
        case IN_KNOBMODE:                           /* a step held: knob page 1 / 2; otherwise tap to change bank on release */
            if (held_t >= 0 && hold.n && ctl_held_long(hold.e[hold.n - 1].at, ms_ticks) && held_row < 0) { knob_page ^= 1; ctl_hold_turned(&hold); }   /* flipping the page is an edit: releasing must not erase the steps */
            else { knob_key = true; }
            dirty = true; break;
        default: break;
        }
    }
    int d = fire_encoder_take();
    if (d) {
        if (patch_view) patch_scroll(d);
        else if (menu_on) menu_turn(d);             /* the menu: SELECT scrolls / changes the value */
        else if (mode == MODE_DRUM) {
            uint8_t sysex[SONICELL_EFFECT_TYPE_MESSAGE_MAX];
            unsigned section = (unsigned)sonicell_section_get(sonicell_selected_section);
            size_t n = 0u;
            /* Outbound-first: initialise a local shadow and send a complete DT1
               effect-type command for every SELECT encoder movement. */
            if (!sonicell_effect_type_valid[section]) {
                sonicell_effect_types[section] = 0u;
                sonicell_effect_type_valid[section] = true;
            }
            n = sonicell_effect_type_turn(sonicell_effect_types, section, d,
                                          sysex, sizeof sysex, 0x10u);
            if (n) {
                /* Do not invent zero-valued parameters after changing an effect.
                   Wait for the SonicCell's type and parameter readback instead. */
                midi_sendn(sysex, (int)n);
                sonicell_effect_type_valid[section] = false;
                sonicell_effect_type_requested[section] = false;
                sonicell_effect_param_invalidate(section);
                sonicell_effect_type_request(section);
            }
            {
                char *o = cat(status_line, section == SONICELL_SECTION_CHORUS ? "Chorus type " : "MFX type ");
                cat_int(o, sonicell_effect_type_get(sonicell_effect_types, section));
            }
        }
        else if (step_mod()) { scroll_tracks(d * VIEW_ROWS); step_used = true; }   /* v0.47: STEP held: 4 tracks a click */
        else if (row_clear_ok() && !fire_held(IN_SHIFT)) {
            held_row_turned = true;
            if (!rt_is_cc(held_row_t)) {
                if (steps_rotate_track(CURPAT, held_row_t, d)) { edited_pattern(CURPAT); dirty = true; }
            }
        }
        else if (fire_held(IN_SHIFT)) {             /* SHIFT + SELECT: tempo (with ALT: x10) */
            int b = BPM + d * (fire_held(IN_ALT) ? 10 : 1);
            BPM = (uint16_t)(b < 40 ? 40 : b > 300 ? 300 : b);
            touched_global(); pop_kind = 1; pop_ms = ms_ticks;
        } else if (mode == MODE_STEP && hold.n && ctl_held_long(hold.e[hold.n - 1].at, ms_ticks) && held_row < 0 && !picker_on()) {
            if (rt_track_is_melodic(held_t)) step_vel_turn(d * (fire_held(IN_ALT) ? 10 : 1));  /* M1-M8 retain SELECT = velocity */
            else step_move_held(d);                 /* T1-T24: SELECT = move the held step left/right */
        } else if (mode == MODE_MUTE && fire_held(IN_ALT)) {   /* STACK is a binary per-track setting; no group selector */
            (void)d;
        } else if (mode == MODE_MUTE && held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks)) {
            int rt = held_mute_track, c = rt_channel(rt) + d;
            rt_set_track_channel(rt, (uint8_t)(c < 1 ? 1 : c > 16 ? 16 : c));
            held_mute_used = true;
            edited_global();
            char *o = cat(status_line, track_name_rt(rt)); o = cat(o, " ch "); cat_int(o, rt_channel(rt));
        } else if (mode == MODE_UNI && fire_held(UNI_EDIT_BTN)) {
            uni_ed = 2; uni_ed_idx = UNI_SEL_SLOT;  /* v0.49 (a tester's ask): ALT + turn SELECT = edit it (knobs 1-4 set it) */
        } else if (mode == MODE_UNI) {              /* v0.49: SELECT = the page's SELECT knob, if it has one */
            uni_knob_t kn; uint8_t m[3];
            if (uni_knob_get(G.uni_page, UNI_SEL_SLOT, &kn)) midi_sendn(m, uni_knob_turn(kn, &uni_kv[G.uni_page][UNI_SEL_SLOT], d, m));
        } else if (fader_mode()) {
            scroll_faders(d);                       /* SELECT: scroll faders */
        } else {
            scroll_tracks(d);                       /* SELECT: scroll tracks */
        }
        dirty = true;
    }
    if (!(playing || ext_playing)) mute_apply(0);   /* v0.40: stopped: queued mutes land now */
    check_hold();
    for (int k = 0; k < 4; k++) {
        int v = fire_knob_take(k);
        if (!v) continue;
        if (menu_on) continue;                      /* the menu uses SELECT only */
        if (mode == MODE_DRUM) {
            unsigned section=(unsigned)sonicell_section_get(sonicell_selected_section);
            unsigned parameter=(unsigned)sonicell_effect_param_banks[section]*4u+(unsigned)k;
            if (parameter >= SONICELL_EFFECT_PARAM_COUNT) continue;
            /* Never write against a guessed effect type or a fabricated zero.
               The SonicCell readback is the only source of the starting value. */
            if (!sonicell_effect_type_valid[section] ||
                !sonicell_effect_param_valid[section][parameter]) {
                sonicell_effect_param_request_bank(section);
                cat(status_line, "FX waiting for readback");
                dirty = true;
                continue;
            }
            int32_t current = sonicell_effect_params[section][parameter];
            sonicell_mfx_param_info_t info;
            bool native = sonicell_mfx_param_info(sonicell_effect_type_get(sonicell_effect_types, section), parameter, &info);
            int32_t next;
            if (native) next = sonicell_mfx_param_adjust(&info, current, v);
            else {
                /* Uncatalogued parameters retain the conservative legacy transport step. */
                int32_t increment = (current >= -127 && current <= 127) ? 1 : 128;
                next = current + (int32_t)v * increment;
                if(next<SONICELL_EFFECT_PARAM_MIN)next=SONICELL_EFFECT_PARAM_MIN;
                if(next>SONICELL_EFFECT_PARAM_MAX)next=SONICELL_EFFECT_PARAM_MAX;
            }
            if(next!=current) {
                uint8_t message[SONICELL_EFFECT_PARAM_MESSAGE_MAX];
                size_t n=sonicell_effect_param_build(message,sizeof message,0x10u,section,parameter,next);
                if(n) {
                    midi_sendn(message,(int)n);
                    /* Keep the local shadow live while the user is moving the knob.
                       A per-detent RQ1 caused the control to lock whenever a reply was
                       delayed, filtered, or not recognised by the parser. The write is
                       reflected optimistically; any genuine SonicCell DT1 readback can
                       still replace it asynchronously in sonicell_effect_param_receive.
                       Do not echo a read request after every write. */
                    sonicell_effect_params[section][parameter] = (int16_t)next;
                    sonicell_effect_param_valid[section][parameter] = true;
                    sonicell_effect_param_requested[section][parameter] = false;
                }
            }
            char display[24];
            if (native) (void)sonicell_mfx_param_format(&info, next, display, sizeof display);
            else { display[0]=0; cat_int(display, next); }
            char *o=cat(status_line,"FX P"); cat_int(o,parameter+1u);
            o=cat(o," "); cat(o,display);
            dirty=true;
            continue;
        }
        if (patch_view) {
            if (k == 0) patch_category_turn(false, v);
            else if (k == 1) patch_category_turn(true, v);
            else if (k == 2) patch_favourite_turn(v);
            else patch_scroll(v);
            continue;
        }
        if (mode == MODE_MUTE && k == 0 && mute_pat_pending >= 0 && ctl_held_long(mute_copy_pat_ms, ms_ticks)) {
            pat_recolour(mute_pat_pending, v);
            mute_pat_recolour_used = true;
            continue;
        }
        if (picker_on()) {                          /* picker: knob 1 = the picked pattern's colour */
            if (k == 0) { pat_recolour(picker_sel, v); picker_used = true; }
            continue;
        }
        if (mode == MODE_STEP && trkvol && held_row < 0) {   /* knob k = row k's track volume, fine */
            rt_trk_level_set(step_view_track(k), rt_track_level(step_view_track(k)) + v);
            continue;
        }
        if (fader_mode()) {
            fset_t s = fset();
            if (held_row >= 0) {          /* setting up the held fader: CC, channel, colour */
                int f = held_row_t;
                if (f >= G.fad_n || k == 3) continue;
                held_row_turned = true;
                if (k == 0) { int c = fad_cc_get(f) + v; fad_cc_set(f, (uint8_t)(c < 0 ? 0 : c > 127 ? 127 : c)); }
                else if (k == 1) { int c = fad_ch_get(f) + v; fad_ch_set(f, (uint8_t)(c < 1 ? 1 : c > 16 ? 16 : c)); }
                else { int c = fad_col_get(f) + v; fad_col_set(f, (uint8_t)(c < 0 ? 0 : c > 15 ? 15 : c)); }
                dirty = true; edited_global();
            } else if (*s.top + k < s.n) {          /* knob k = row k's fader, fine */
                fader_set(*s.top + k, fad_val_get(*s.top + k) + v);
            }
            continue;
        }
        if (mode == MODE_UNI) {                     /* v0.31 UNIVERSAL */
            int pg = G.uni_page;
            if (uni_ed == 1) {                      /* editing a pad: knob k = one of its settings (uni_edit_pad) */
                int key = uni_pad_key(uni_ed_idx, uni_ed_layer);
                const uint8_t *e = uni_entry(pg, key);
                uni_pad_t p = e ? uni_pad_of(e) : uni_pad_blank();
                uni_edit_pad(&p, uni_ed_kpage, k, v, uni_ed_layer);
                uint8_t ne[UNI_ENT];
                uni_pad_enc(ne, uni_ed_idx, uni_ed_layer, p);
                if (p.type != UT_OFF) uni_set(pg, key, ne, false);
                else if (e) uni_set(pg, key, ne, true);   /* type "off" = the pad is cleared */
                dirty = true;
                continue;
            }
            if (uni_ed == 2 || fire_held(UNI_EDIT_BTN)) {   /* ALT (v0.42: or mapping) + turn a knob: edit it (that first turn only picks it) */
                if (uni_ed != 2) { uni_ed = 2; uni_ed_idx = (G.uni_bank & 3) * 4 + k; dirty = true; continue; }
                int key = uni_knob_key(uni_ed_idx);
                const uint8_t *e = uni_entry(pg, key);
                uni_knob_t kn = e ? uni_knob_of(e) : uni_knob_blank();
                uni_edit_knob(&kn, k, v);
                uint8_t ne[UNI_ENT];
                uni_knob_enc(ne, uni_ed_idx, kn);
                if (kn.type != UK_NONE) uni_set(pg, key, ne, false);
                else if (e) uni_set(pg, key, ne, true);
                dirty = true;
                continue;
            }
            int slot = (G.uni_bank & 3) * 4 + k;    /* playing: the bank's knob sends its CC / pitch bend */
            uni_knob_t kn;
            if (!uni_knob_get(pg, slot, &kn)) continue;
            uint8_t m[3];
            midi_sendn(m, uni_knob_turn(kn, &uni_kv[pg][slot], v, m));
            uni_last_knob = slot; dirty = true;
            continue;
        }
        if (held_t >= 0 && hold.n && ctl_held_long(hold.e[hold.n - 1].at, ms_ticks) && held_row < 0) { /* long-held step: per-step knob editing */
            if (rt_track_is_melodic(held_t) && knob_page == 0 && k == 3 && fire_held(IN_SHIFT)) v *= 8;
            int got = 0;
            for (int i = 0; i < hold.n; i++) {
                int r = step_knob(hold.e[i].t, hold.e[i].s, k, v, i == hold.n - 1);
                if (r > got) got = r;
            }
            if (got) ctl_hold_turned(&hold);        /* a knob that means something here: letting go must not erase them */
            if (got == 2) { dirty = true; edited_pattern(CURPAT); }
            continue;
        }
        if (held_row >= 0) {
            int t = held_row_t;
            if (k == 3) {
                held_row_turned = true;
                if (!row_clear_ok()) continue;
                if (row_knob4 == ROW_IDLE) row_knob4 = fire_held(IN_SHIFT) ? ROW_TYPE : ROW_SHIFT;
                if (row_knob4 == ROW_SHIFT) {
                    if (mode == MODE_STEP) row_nudge_rt(CURPAT, t, v);
                    else row_nudge_rt(CURPAT, engine_step_track(t), v);
                    dirty = true;
                    continue;
                }
                /* Only switch type while SHIFT is still held. Ignore trailing turns. */
                if (!fire_held(IN_SHIFT)) continue;
                if (mode == MODE_STEP) {
                    if ((v > 0) == rt_is_cc(t)) continue;
                    if (held_notes[t].n) { play_release(&held_notes[t], &OUT); batch_flush(); }
                    rt_set_cc_type(t, v > 0);
                } else {
                    if (is_mel(t) || (v > 0) == is_cc(t)) continue;
                    if (held_notes[engine_state_track(t)].n) { play_release(&held_notes[engine_state_track(t)], &OUT); batch_flush(); }
                    int rt = engine_step_track(t);
                    if (rt < 0 || rt >= RT_DRUM_TRACKS) continue;
                    G.cc_trk[rt >> 3] ^= (uint8_t)(1u << (rt & 7));
                }
                dirty = true; edited_global();
                continue;
            }
            held_row_turned = true;
            if (k == 2) {                           /* the CC this track's step locks send */
                if (mode == MODE_STEP) {
                    if (rt_is_cc(t)) continue;
                    uint8_t *lc = rt_track_lock_cc_p(t);
                    int c = *lc + v;
                    *lc = (uint8_t)(c < 0 ? 0 : c > 127 ? 127 : c);
                } else {
                    if (is_cc(t)) continue;
                    uint8_t *lc = lock_cc_p(t);
                    int c = *lc + v;
                    *lc = (uint8_t)(c < 0 ? 0 : c > 127 ? 127 : c);
                }
                dirty = true; edited_global();
                continue;
            }
            if (k == 1) {
                bool mel = mode == MODE_STEP ? rt_track_is_melodic(t) : is_mel(t);
                int old = mode == MODE_STEP ? (mel ? m_cur[t - RT_DRUM_TRACKS] : rt_note(t)) : (mel ? m_cur[mel_cur_index(t)] : tnote(t));
                int n = old + v;
                n = n < 1 ? 1 : n > 127 ? 127 : n;
                if (n == old) continue;
                if (mel) { if (mode == MODE_STEP) m_cur[t - RT_DRUM_TRACKS] = n; else m_cur[mel_cur_index(t)] = n; }
                else if (mode == MODE_STEP) rt_set_track_note(t, (uint8_t)n);
                else set_tnote(t, (uint8_t)n);
                if (mode == MODE_STEP) rt_audition(t, (uint8_t)n, LEVEL_VEL[LV_NORMAL]);
                else audition(t, (uint8_t)n, LEVEL_VEL[LV_NORMAL]);
                if (mel) { dirty = true; continue; }
            }
            else {
                int ch = (mode == MODE_STEP ? rt_channel(t) : tchan(t)) + v;
                ch = ch < 1 ? 1 : ch > 16 ? 16 : ch;
                if (mode == MODE_STEP) rt_set_track_channel(t, (uint8_t)ch);
                else set_tchan(t, (uint8_t)ch);
            }
            dirty = true; edited_global();
            continue;
        }
        int kc = kctx(), b = (kc == KC_PATTERN && mode == MODE_MUTE) ? 0 : (*kc_bank(kc) & 3), f = kb_fn(kc, b, k);   /* MUTE uses its single bank; other sections retain bank selection */
        if (kc == KC_PATTERN && b >= (G.pat_knob_banks ? G.pat_knob_banks : 2)) continue;
        if (f == KB_SWING) {
            int s = G.swing + v;
            G.swing = (uint8_t)(s < 50 ? 50 : s > 75 ? 75 : s);
            dirty = true; touched_global(); pop_kind = 2; pop_ms = ms_ticks;
            continue;
        }
        if (f == KB_PADVEL) {                       /* v0.42: the live pads' velocity */
            int x = pad_velocity() + v;
            G.pad_vel = (uint8_t)(x < 1 ? 1 : x > 127 ? 127 : x);
            char *po = cat(status_line, "pad vel "); cat_int(po, G.pad_vel);
            dirty = true; touched_global();
            continue;
        }
        if (f == KB_TEMPO) {
            int t = (int)BPM + v;
            BPM = (uint16_t)(t < 40 ? 40 : t > 300 ? 300 : t);
            dirty = true; touched_global(); pop_kind = 1; pop_ms = ms_ticks;
            continue;
        }
        uint8_t ch = (uint8_t)(kb_chan(kc, b, k) - 1);
        if (kc == KC_PATTERN) {
            int rt = armed_track >= 0 && armed_track < RT_TRACKS ? armed_track : -1;
            int legacy = rt < 0 && mode == MODE_MUTE && held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks) ? held_mute_track : -1;
            if (rt >= 0) ch = (uint8_t)(rt_channel(rt) - 1);
            else if (legacy >= 0) ch = (uint8_t)(tchan(legacy) - 1);
        }
        char *o;
        bool live_track_cc = kc == KC_PATTERN && mode == MODE_MUTE &&
            (armed_track >= 0 || (held_mute_track >= 0 && ctl_held_long(held_mute_ms, ms_ticks)));
        uint8_t *knob_value = &kb_val[kc][b][k];
        int live_slot = live_track_cc ? pattern_fader_slot((int)ch + 1, f, true, 64) : -1;
        if (*kc_abs(kc, b, k)) {                    /* absolute: the knob moves a value 0-127 and sends it */
            int x;
            if (kc == KC_PATTERN) {
                int slot = live_track_cc ? live_slot : pattern_fader_slot((int)ch + 1, f, true, 64);
                if (slot < 0) { cat(status_line, "FADERS full"); continue; }
                x = (int)fad_val_get(slot) + v;
                fad_val_set(slot, (uint8_t)(x < 0 ? 0 : x > 127 ? 127 : x));
                *knob_value = fad_val_get(slot); edited_global();
            } else { x = *knob_value + v; *knob_value = (uint8_t)(x < 0 ? 0 : x > 127 ? 127 : x); }
            midi_send3((uint8_t)(0xB0 | ch), (uint8_t)f, *knob_value);
            o = cat(status_line, "CC"); o = cat_int(o, f); o = cat(o, "="); cat_int(o, *knob_value);
            if (live_track_cc) {
                pat_live_cc = f; pat_live_value = *knob_value; pat_live_cc_ms = ms_ticks;
            }
        } else {                                    /* relative: 64 +- steps (65 = one step clockwise) */
            if (v > 63) v = 63;
            if (v < -63) v = -63;
            midi_send3((uint8_t)(0xB0 | ch), (uint8_t)f, (uint8_t)(64 + v));
            if (kc == KC_PATTERN) {
                int x = (int)*knob_value + v;
                *knob_value = (uint8_t)(x < 0 ? 0 : x > 127 ? 127 : x);
                if (live_track_cc) {
                    if (live_slot >= 0) { fad_val_set(live_slot, *knob_value); edited_global(); }
                    pat_live_cc = f; pat_live_value = *knob_value; pat_live_cc_ms = ms_ticks;
                }
            }
            o = cat(status_line, "CC"); o = cat_int(o, f);
            o = cat(o, v > 0 ? "+" : "-"); cat_int(o, v > 0 ? v : -v);
        }
        dirty = true;
    }
}

/* ---------- MIDI in ---------- */

static crash_info_t crash_boot;                     /* what the backup registers held at boot (the last crash, if any) */
/* v0.39 the last crash also lives in FLASH (store2 kind 61). The backup registers survive a reset but not a power-off
   (the Fire has no backup battery), so a crash on a computer, with no Pi to save it at once, vanished when the Fire was
   unplugged. Record: a magic word, then crash_info_t's first 15 words (valid .. stack_min). At boot a crash in the
   registers that flash does not hold yet is copied there (alone, at a quiet moment); no crash in the registers but one
   in flash = the flash copy is the crash on record (About, 06). 06 01 clears both. */
#define CRASH_REC_MAGIC 0x31465243u                 /* "CRF1" */
#define CRASH_REC_WORDS 15
typedef struct { uint32_t magic; uint32_t w[CRASH_REC_WORDS]; } crash_rec_t;
_Static_assert(sizeof(crash_rec_t) == CP_CRASH_LEN && KIND_CRASH == CP_KIND_CRASH && KIND_CRASH < S2_KINDS, "the crash record size and kind");
_Static_assert(offsetof(crash_info_t, stack_min) == offsetof(crash_info_t, valid) + 4 * (CRASH_REC_WORDS - 1),
               "valid .. stack_min are the 15 words the record keeps");
static crash_rec_t crash_rec;                       /* what flash holds (or is about to) */
static bool crash_pend;                             /* crash_rec waits to be written */
static void crash_load(crash_info_t *ci)
{
    memset(ci, 0, sizeof *ci);
    if (!bk_valid()) return;
    ci->valid = 1; ci->cause = RTC->BKP1R & 0xFFFFu; ci->stage = RTC->BKP13R;
    ci->pc = RTC->BKP3R; ci->lr = RTC->BKP4R; ci->psr = RTC->BKP5R; ci->cfsr = RTC->BKP6R; ci->hfsr = RTC->BKP7R; ci->addr = RTC->BKP8R;
    ci->up_ms = RTC->BKP9R; ci->count = RTC->BKP10R; ci->total = RTC->BKP11R; ci->build = RTC->BKP14R;
    ci->sp = RTC->BKP15R; ci->stack_min = RTC->BKP16R;
}

static uint8_t sx[40];
static unsigned sx_len;
static bool sx_on;

/* Host protocol (the Pi -> the Fire). SysEx, the non-commercial id 7D, then "ORC" and a command:
     F0 7D 4F 52 43 <cmd> <data...> F7
     00                hello: the Fire answers F0 7D 4F 52 43 00 <version> F7 (so a host can find it)
     01 / 02           (the PI VU bars' levels / on-off until v0.35: accepted and ignored since v0.36)
     03 / 04 / 05      (light speed / a show / scrolling text until v0.31: ignored like any unknown command)
     06 [1]            the last crash on record (cause, PC, LR, stage ...: crash.h); 06 01 also clears it
     0D <0-31>         queue a pattern for the next bar, like PATTERN up / down (v0.30, ctl.h)
     0E <0|1>          bar messages (0F, Fire -> host) off / on; off at power-on (v0.30, ctl.h)
     10-15             UNIVERSAL pages (v0.31): write (begin / chunk / commit), read, list, clear (ctl.h, uni.h, USER_GUIDE)
   Anything else is ignored. 07-0C: USER_GUIDE "The host protocol". Version 2 = v0.30 (0D / 0E / 0F), 3 = v0.31 (10-15),
   5 = v0.31d (1A-1E; 4 was the rolled-back v0.32's 18 / 19 and is never used). */
#define HOST_VERSION 7                              /* remote input (20); ORC host mode commands removed */
#ifdef CRASH_TEST
static void __attribute__((noinline)) bench_smash(void)   /* overruns its own buffer: the canary must catch it */
{
    volatile char b[8];
    for (int i = 0; i < 40; i++) ((volatile char *)b)[i] = '0';
}
#endif

static void __attribute__((noinline)) host_cmd(const uint8_t *p, unsigned n)
{
#ifdef CRASH_TEST                                   /* BENCH BUILDS ONLY (never in the shipped image): 7E 00 = bus fault, 7E 01 = hang, 7E 02 = undefined instruction, 7E 03 = stack smash */
    if (n == 2 && p[0] == 0x7E) {
        if (p[1] == 0) { volatile uint32_t *bad = (volatile uint32_t *)0xFFFFFFF0u; (void)*bad; }
        if (p[1] == 1) { for (;;) {} }
        if (p[1] == 2) { __asm volatile("udf #0"); }
        if (p[1] == 3) bench_smash();
        if (p[1] == 5) {                            /* a CPU write to a watched word: DebugMon must record it */
            NVIC_DisableIRQ(TIM4_IRQn);             /* (TIM4 re-arms + disarms the same comparator) */
            volatile uint32_t x = 0;
            DWT->COMP0 = (uint32_t)&x; DWT->MASK0 = 2; DWT->FUNCTION0 = 6;
            x = 0x5A5A5A5Au;
            for (volatile int i = 0; i < 100; i++) {}
            DWT->FUNCTION0 = 0;
            NVIC_EnableIRQ(TIM4_IRQn);
        }
        if (p[1] == 6) tim4_bench = 3;              /* TIM4's SP moved by 8 (kind 3): its stack check must record it */
        if (p[1] == 7) tim4_bench = 5;              /* TIM4's saved return overwritten (kind 5) */
        if (p[1] == 8) tim4_bench = 1;              /* v0.33b: TIM4 handed 0xFFFFFFFF as its entry address: noted, NO reset */
        if (p[1] == 4) {                            /* jump into RAM (two NOPs on the stack): the MPU must stop it at once */
            volatile uint16_t code[4] = {0xBF00, 0xBF00, 0x4770, 0xBF00};   /* nop, nop, bx lr */
            ((void (*)(void))((uint32_t)code | 1u))();
        }
        return;
    }
#endif
    ctl_host_t h = ctl_host_parse(p, n);
    switch (h.cmd) {
    case HC_HELLO:
        if (tud_midi_mounted()) {
            static const uint8_t R[] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, 0x00, HOST_VERSION, 0xF7};
            tud_midi_stream_write(0, R, sizeof R);
        }
        break;
    case HC_CRASH:                                  /* the last crash on record (06), and clear it (06 01) */
        if (tud_midi_mounted()) {
            uint8_t msg[CRASH_REPLY_LEN + 2];
            msg[0] = 0xF0;
            bool tn = t4_note.magic == T4_NOTE_MAGIC;   /* the TIM4 check note is LIVE (this run + any before the reset) */
            crash_boot.t4_count = tn ? t4_note.count : 0; crash_boot.t4_ms = tn ? t4_note.ms : 0;
            crash_boot.t4_kind = tn ? t4_note.kind : 0; crash_boot.t4_seen = tn ? t4_note.seen : 0;
            crash_boot.t4_want = tn ? t4_note.want : 0; crash_boot.t4_exc = tn ? t4_note.exc : 0;
            crash_reply(&crash_boot, msg + 1);
            msg[CRASH_REPLY_LEN + 1] = 0xF7;
            tud_midi_stream_write(0, msg, sizeof msg);
        }
        if (h.arg == 1) {
            RTC->BKP1R = 0; RTC->BKP11R = 0; memset(&crash_boot, 0, sizeof crash_boot); crash_snap.magic = 0; t4_note.magic = 0;
            if (crash_rec.w[0]) {                   /* v0.39: flash's copy is cleared too (a cleared record: valid 0) */
                if (saving_kind == KIND_CRASH && store2_busy_kind() == KIND_CRASH) { store2_cancel(); saving_kind = -1; }
                memset(crash_rec.w, 0, sizeof crash_rec.w); crash_rec.magic = CRASH_REC_MAGIC; crash_pend = true;
                if (!save_run) { saver_start(); save_aux_only = G.autosave_off && !save_forced_run; }
            }
        }
        break;
    case HC_PEEK:                                   /* read one word (09): RAM, flash, peripheral / core registers */
        if (tud_midi_mounted()) {
            uint8_t msg[18] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, 0x09};
            memcpy(msg + 6, h.data, 5);             /* the address, as asked (so a reply can't be paired with the wrong ask) */
            crash_pack32(*(volatile const uint32_t *)(uint32_t)h.arg, msg + 11);
            msg[16] = 0; msg[17] = 0xF7;            /* (spare byte, 0) */
            tud_midi_stream_write(0, msg, sizeof msg);
        }
        break;
    case HC_STACK:                                  /* the stack around the last fault (08) */
        if (tud_midi_mounted()) {
            static uint8_t msg[CRASH_STACK_REPLY_LEN + 2];
            int ok = crash_boot.valid && crash_snap.magic == SNAP_MAGIC;
            msg[0] = 0xF0;
            crash_stack_reply(ok, crash_snap.base, crash_snap.w, msg + 1);
            msg[CRASH_STACK_REPLY_LEN + 1] = 0xF7;
            tud_midi_stream_write(0, msg, sizeof msg);
        }
        break;
    case HC_STATUS:                                 /* read only: what the pads / saver are doing (host tests, debugging) */
        if (tud_midi_mounted()) {
            uint32_t lmax = loop_max_us > 16383 ? 16383 : loop_max_us;
            if (h.arg == 1) { loop_max_us = 0; fire_vdd_reset(); }   /* 07 01: measure from now on (v0.33b: the supply too) */
            uint32_t stack_depth = (uint32_t)&_estack - stack_low();
            if (stack_depth > 16383) stack_depth = 16383;
            const uint8_t R[] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, 0x07,
                0, 127, 0, 0, 0,                    /* (the PI VU bars until v0.35: gone; 127 = no light mode) */
                unsaved(), save_lazy_due != 0, saves_global,
                playing, ext_playing, (uint8_t)(G.lt_mode & 127), (uint8_t)(G.lt_speed & 127), menu_on,
                0,                                  /* (PI VU frames drawn until v0.35) */
                (uint8_t)(stack_depth >> 7 & 127), (uint8_t)(stack_depth & 127),   /* deepest stack use since boot, bytes */
                0, 0,                               /* (the ORC surface + its channel until v0.35: gone) */
                (uint8_t)(lmax >> 7 & 0x7F), (uint8_t)(lmax & 0x7F),   /* v0.31: the longest main-loop pass since boot / 07 01, us (16383 = more) */
                0xF7};
            tud_midi_stream_write(0, R, sizeof R);
        }
        break;
    case HC_QUEUE: {                                /* 0D: the PATTERN buttons' rule (pattern_step / the picker), from the host */
        int q = queued_pat;
        int r = ctl_queue_pat(h.arg, false, 0, PATTERNS, playing || ext_playing, CURPAT, &q);
        if (r == CQ_QUEUE) queued_pat = q;
        else if (r == CQ_NOW) { CURPAT = (uint8_t)h.arg; queued_pat = -1; }
        if (r != CQ_REFUSE) { dirty = true; chain_n = 0; touched_global(); }
        if (tud_midi_mounted()) {
            const uint8_t R[] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, 0x0D, (uint8_t)(r != CQ_REFUSE), (uint8_t)(CURPAT & 0x7F),
                                 (uint8_t)(queued_pat >= 0 ? queued_pat & 0x7F : CTL_NO_SLOT), 0, 0xF7};
            tud_midi_stream_write(0, R, sizeof R);
        }
        break;
    }
    case HC_BARS:                                   /* 0E: bar messages (0F) off / on */
        bar_msgs = h.arg == 1;
        break;
    case HC_UBEGIN: uni_host_begin(h.arg, h.len); break;   /* v0.31 UNIVERSAL pages (uni.h, USER_GUIDE) */
    case HC_UCHUNK: uni_host_chunk((uint32_t)h.arg, h.data, h.len); break;
    case HC_UCOMMIT: uni_host_commit((uint32_t)h.arg); break;
    case HC_UCLEAR: uni_host_clear(h.arg); break;
    case HC_INPUT: {                                /* 20: remote input (v0.31r, remote.h): answered 20 <sub> <result> <armed> */
        int res = rin_cmd(&rin, h.arg, h.data, h.len, ms_ticks);
        if (tud_midi_mounted()) {
            uint8_t msg[10] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, 0x20, (uint8_t)(h.arg & 0x7F), (uint8_t)res, rin.armed, 0xF7};
            tud_midi_stream_write(0, msg, sizeof msg);
        }
        break;
    }
    case HC_UREAD:                                  /* 13: a page as the Fire plays it now (its edits not saved yet included) */
        if (tud_midi_mounted()) {
            uint32_t bl, off = h.len;
            const uint8_t *b = uni_base(h.arg, &bl);
            uint32_t len = uni_patched_len(b, bl, uni_ps, UNI_SLOTS, h.arg, UNI_ALL);
            uint32_t n = off > len ? 0 : (len - off > UNI_CHUNK ? UNI_CHUNK : len - off);
            uint8_t m[12 + UNI_CHUNK + 1] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, 0x13, (uint8_t)(off > len ? UR_BAD : UR_OK), (uint8_t)h.arg,
                                             (uint8_t)(len >> 7 & 0x7F), (uint8_t)(len & 0x7F), (uint8_t)(off >> 7 & 0x7F), (uint8_t)(off & 0x7F)};
            if (n) uni_patched_read(b, bl, uni_ps, UNI_SLOTS, h.arg, UNI_ALL, off, m + 12, n);
            m[12 + n] = 0xF7;
            tud_midi_stream_write(0, m, 13 + n);
        }
        break;
    case HC_ULIST:                                  /* 14: every page's length, checksum and name, the budget */
        if (tud_midi_mounted()) {
            uint8_t m[14 + UNI_PAGES * 12 + 1];
            uint32_t used = 0;
            for (int p = 0; p < UNI_PAGES; p++) used += uni_size(p);
            const uint8_t hd[14] = {0xF0, 0x7D, 0x4F, 0x52, 0x43, 0x14, UNI_PAGES, (uint8_t)(UNI_BUDGET >> 7 & 0x7F), (uint8_t)(UNI_BUDGET & 0x7F),
                                    (uint8_t)(used >> 7 & 0x7F), (uint8_t)(used & 0x7F), (uint8_t)(uw.state ? uw.page : 127),
                                    G.uni_page, mode == MODE_UNI};
            memcpy(m, hd, sizeof hd);
            for (int p = 0; p < UNI_PAGES; p++) {
                uint8_t *q = m + 14 + 12 * p;
                uint32_t bl;
                const uint8_t *b = uni_base(p, &bl);
                uni_cached(p);                      /* (length + sum cached per page change: no walk here) */
                uint32_t len = uni_cache[p].len, sum = uni_cache[p].sum;
                for (int i = 0; i < UNI_NAME; i++) q[4 + i] = b ? b[1 + i] : ' ';   /* (edits never change the name) */
                q[0] = (uint8_t)(len >> 7 & 0x7F); q[1] = (uint8_t)(len & 0x7F); q[2] = (uint8_t)(sum >> 7 & 0x7F); q[3] = (uint8_t)(sum & 0x7F);
            }
            m[sizeof m - 1] = 0xF7;
            tud_midi_stream_write(0, m, sizeof m);
        }
        break;
    default: break;
    }
}

static void __attribute__((noinline)) midi_in_byte(uint8_t b, uint32_t now)
{
    if (b == 0xF8) {
        ext_clock = true; ext_last_ms = ms_ticks;
        if (ext_playing) {
            /* 12 ticks per pair of steps: the even step on tick 0, the odd (swung) one once its tick
               is reached. Once per pair, so turning swing mid-pair can't skip or double a step. */
            int pos = (int)(ext_ticks % 12);
            if (ext_tick_plays(pos, ext_late(), &ext_odd_due)) {
                if (pos == 0) { if (ext_even_at) ext_step_len = (now - ext_even_at) / 2; ext_even_at = now; }
                ext_step_at = now;
                play_step(gstep, now); gstep++;
            }
            ext_ticks++;
        }
        return;
    }
    if (b == 0xFA) {
        all_notes_off();                            /* a start without a stop first: clean slate */
        ext_clock = true; ext_last_ms = ms_ticks; playing = false; ext_playing = true; ext_ticks = 0; gstep = 0;
        ext_step_at = ext_even_at = ext_step_len = 0; ext_odd_due = false; rec_chord_t = -1;
         dirty = true; return;
    }
    if (b == 0xFB) { ext_playing = true; dirty = true; return; }
    if (b == 0xFC) { stop(false); return; }
    if (b == 0xF0) { sx_on = true; sx_len = 0; }
    if (sx_on) {
        if (sx_len < sizeof sx) sx[sx_len++] = b;
        if (b == 0xF7) {
            static const uint8_t DFU[] = {0xF0, 0x47, 0x7F, 0x43, 0x72, 0x00, 0x00, 0xF7};
            const uint8_t *hp; unsigned hn;
            if (sx_len == sizeof DFU && !memcmp(sx, DFU, sizeof DFU)) dfu_requested = true;
            else if (sx_len >= 7u && sx[1] == 0x41u && sx[5] == 0x25u && sx[6] == 0x12u) {
                if(!sonicell_effect_type_receive(sx,sx_len))sonicell_effect_param_receive(sx,sx_len);
            }
            else if (ctl_sysex_payload(sx, sx_len, sizeof sx, &hp, &hn))
                host_cmd(hp, hn);                   /* F0 7D 'O' 'R' 'C' <cmd + data> F7 (a message longer than the buffer is dropped) */
            sx_on = false;
        }
    }
}

static void __attribute__((noinline)) midi_task(uint32_t now)
{
    if (!tud_midi_mounted()) return;
    uint8_t pkt[4];
    static const uint8_t len[16] = {0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1};
    while (tud_midi_packet_read(pkt)) {
        /* Normal FLAME mode has one MIDI cable: sequencer MIDI and host SysEx share it. */
        uint8_t n = len[pkt[0] & 0xF];
        uint8_t cin = pkt[0] & 0xF;
        if (cin == 0xB) fader_follow(pkt[1], pkt[2], pkt[3]);   /* v0.31c: a CC (USB-MIDI packets always carry its status) */
        if (cin == 0x9) record_in(pkt[1] & 0xF, pkt[2], pkt[3], now);   /* v0.39m: a note-on: REC takes it (record_in) */
        if (cin == 0x8 || (cin == 0x9 && !pkt[3]))
            rec_release(REC_KEY_MIDI(pkt[1] & 0xF, pkt[2] & 0x7F), now);   /* v0.49: its note-off = its length */
        /* MIDI Auto In: channel voice messages on the selected input channel follow the armed track's output channel.
           This includes CC (MSB/LSB), Program Change and pitch bend; system messages and other channels pass untouched. */
        int in_ch = G.midi_in_ch ? G.midi_in_ch : 16;
        if (armed_track >= 0 && armed_track < RT_TRACKS && cin >= 0x8 && cin <= 0xE &&
            (pkt[1] & 0x0F) == (uint8_t)(in_ch - 1)) {
            uint8_t thru[3] = { (uint8_t)((pkt[1] & 0xF0) | (rt_channel(armed_track) - 1)), pkt[2], pkt[3] };
            midi_sendn(thru, n);
        }
        for (uint8_t i = 0; i < n; i++) midi_in_byte(pkt[1 + i], now);
    }
}

/* ---------- save / load ---------- */

static const int PAT_ID[PATTERNS] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
static void pat_reader(const void *ctx, uint32_t off, uint8_t *dst, uint32_t n) { steps_record_read(*(const int *)ctx, off, dst, n); }

/* Erase the area and write the current state: the global record + one sparse record per pattern
   (old full-size records are dropped here). */
/* v0.31: UNIVERSAL pages live only in flash, so compaction copies them into this dedicated
   scratch buffer plus the MIDI batch buffer before erasing the save area. */
static uint8_t compact_scratch[3072];
#define UNI_SCRATCH (sizeof compact_scratch + sizeof batch)
_Static_assert(UNI_BUDGET <= UNI_SCRATCH, "the pages must fit the compaction scratch");
_Static_assert(CP_KIND_PAT == KIND_PAT(0) && CP_KIND_UNI == KIND_UNI(0), "compact.h kinds");
static bool pat_keep_cb(int p)                      /* an empty pattern with default lengths needs no record */
{
    if (steps_pattern_size(p)) return true;
    for (int rt = 0; rt < RT_TRACKS; rt++) if (steps_len[p][rt]) return true;
    return false;
}
static uint32_t pat_len_cb(int p) { return steps_record_len(p); }
static bool compact_all(void)
{
    if (pat_stuck) return false;                    /* a pattern we couldn't load would be written empty: never */
    saving_kind = -1;
    batch_flush();                                  /* (the batch buffer is part of the page scratch) */
    for (int i = 0; i < UNI_SLOTS; i++) if (uni_ps[i].state == US_SAVE) uni_ps[i].state = US_PEND;
    G_snap = G;
    const compact_t c = {&G_snap, sizeof G_snap, PATTERNS, pat_keep_cb, pat_len_cb, pat_reader, PAT_ID,
                         compact_scratch, sizeof compact_scratch, sizeof batch, batch,
                         crash_rec.w[0] ? (const void *)&crash_rec : 0};   /* v0.39: a cleared record is not kept */
    uint32_t kept = 0;
    int r = compact_run(&c, &kept);
    if (r == CP_REFUSED) return false;              /* nothing was touched */
    uni_gen++;
    for (int p = 0; p < UNI_PAGES; p++) uni_touch(p);
    bool ok = r == CP_OK;
    if (ok) for (int p = 0; p < PATTERNS; p++) steps_saved[p] = (uint16_t)steps_pattern_size(p);
    if (ok) { pat_dirty = 0; global_dirty = false; G_saved_sum = g_sum(&G_snap); crash_pend = false; }   /* crash record from RAM */
    if (ok && uni_dirty()) save_soon();             /* v0.31: page edits still waiting are saved after it */
    return ok;
}

/* Background save: one record at a time, a few flash words per main-loop pass (see saver_poll). */

static void saver_start(void) { save_run = true; save_due = 0; save_forced_run = save_force; save_force = false; save_aux_only = false; dirty = true; }

/* v0.31: the stored page + its edits, through the cursor set up when the save began: O(1) per flash word (review
   2026-10-27: re-walking the page per word took 7-10 us a word = 1-2 ms per quiet pass) */
static void uni_save_reader(const void *ctx, uint32_t off, uint8_t *dst, uint32_t n) { (void)ctx; uni_cur_read(&uni_wcur, off, dst, n); }
static void saver_poll(bool quiet_moment)
{
    if (uw.state) return;                           /* v0.31: a host page write owns the writer (uni_poll steps it) */
    if (store2_busy()) {
        if (quiet_moment) store2_step(8);           /* ~8 x 16 us of flash stall per pass */
        if (!store2_busy() && store2_last_failed()) {   /* write failed: mark it unsaved again, retry later */
            if (saving_kind == S2_KIND_GLOBAL) global_dirty = true;
            else if (IS_KIND_PAT(saving_kind)) pat_dirty |= (uint32_t)(1u << (saving_kind - KIND_PAT(0)));
            else if (IS_KIND_UNI(saving_kind)) uni_slots_state(saving_kind - KIND_UNI(0), US_SAVE, US_PEND);
            else if (saving_kind == KIND_CRASH) crash_pend = true;   /* v0.39 */
            save_run = false; save_due = ms_ticks + 10000; if (!save_due) save_due = 1;
            if (save_forced_run) save_force = true;     /* a SAVE NOW that failed retries even with AUTOSAVE off */
        } else if (!store2_busy() && saving_kind == S2_KIND_GLOBAL) { G_saved_sum = g_sum(&G_snap); saves_global = (saves_global + 1) & 127; }   /* what was written */
        else if (!store2_busy() && IS_KIND_PAT(saving_kind)) steps_saved[saving_kind - KIND_PAT(0)] = (uint16_t)saving_size;
        else if (!store2_busy() && IS_KIND_UNI(saving_kind)) { uni_slots_state(saving_kind - KIND_UNI(0), US_SAVE, US_FREE); uni_gen++; dirty = true; }   /* now in flash */
        if (!store2_busy()) saving_kind = -1;
        return;
    }
    if (!save_run) return;
    if (global_dirty && g_sum(&G) == G_saved_sum) global_dirty = false;   /* e.g. pattern 1 -> 2 -> 1: nothing new */
    int kind = -1, p = -1;
    if (save_aux_only) p = PATTERNS;                /* crash-only: skip settings, patterns and pages */
    else if (global_dirty) kind = S2_KIND_GLOBAL;
    else for (p = 0; p < PATTERNS; p++) if ((pat_dirty & ~pat_stuck) >> p & 1) { kind = KIND_PAT(p); break; }
    uint32_t ulen = 0;
    int udrop = -1;
    if (kind < 0 && !save_aux_only)               /* v0.31: a UNIVERSAL page with edits, if it fits the budget with the others as STORED */
        for (p = 0; p < UNI_PAGES && kind < 0; p++) {
            if (!uni_has_slots(p, 1u << US_PEND)) continue;
            uint32_t bl, others = 0;
            const uint8_t *b = uni_base(p, &bl);
            ulen = uni_patched_len(b, bl, uni_ps, UNI_SLOTS, p, (1u << US_PEND) | (1u << US_SAVE));   /* (one pass, once per save) */
            for (int q = 0; q < UNI_PAGES; q++) if (q != p) { uint32_t ql; if (uni_base(q, &ql)) others += ql; }
            if (others + ulen <= UNI_BUDGET) { kind = KIND_UNI(p); break; }
            if (udrop < 0) udrop = p;
        }
    if (kind < 0 && udrop >= 0) {                   /* no page's edits can ever fit (pages grew meanwhile): dropped, never stuck (USER_GUIDE) */
        uni_drop_edits(udrop, "edits dropped");
        return;                                     /* (the run goes on next pass) */
    }
    if (kind < 0 && crash_pend) kind = KIND_CRASH;  /* v0.39 the last crash (from crash_rec) */
    if (kind < 0) { save_run = false; save_waiting_compact = false; dirty = true; return; }
    if (kind == S2_KIND_GLOBAL) G_snap = G;
    else if (IS_KIND_PAT(kind)) saving_size = steps_pattern_size(p);
    else if (IS_KIND_UNI(kind)) {                                          /* these edits go into this record (an edit to one of them cancels it) */
        uint32_t bl;
        const uint8_t *b = uni_base(p, &bl);       /* (the page being written is not the newest until its commit word) */
        uni_slots_state(p, US_PEND, US_SAVE);
        uni_cur_init(&uni_wcur, b, bl, uni_ps, UNI_SLOTS, p, 1u << US_SAVE);
    }
    bool begun = kind == S2_KIND_GLOBAL ? store2_begin(kind, &G_snap, sizeof G_snap)   /* from a snapshot */
               : IS_KIND_UNI(kind) ? store2_begin_src(kind, ulen, uni_save_reader, &UNI_ID[p])
               : kind == KIND_CRASH ? store2_begin(kind, &crash_rec, sizeof crash_rec)   /* (a clear cancels it first) */
                                        : store2_begin_src(kind, steps_record_len(p), pat_reader, &PAT_ID[p]);   /* live: edits cancel it */
    if (begun) {
        if (kind == S2_KIND_GLOBAL) global_dirty = false; else if (IS_KIND_PAT(kind)) pat_dirty &= (uint32_t)~(1u << p);
        else if (kind == KIND_CRASH) crash_pend = false;
        saving_kind = kind;
        return;
    }
    if (IS_KIND_UNI(kind)) uni_slots_state(p, US_SAVE, US_PEND);   /* (not begun: they wait) */
    /* no room: erase + rewrite everything, but only while stopped (it stalls ~1-2 s) */
    if (!playing && !ext_playing) { if (!compact_all()) memcpy(status_line, "full", 5); save_run = false; save_waiting_compact = false; }
    else save_waiting_compact = true;
    dirty = true;
}

/* The external 32-knob controller has a fixed, channel-matched FLAME fader bank:
   1-16 = CC 7 volume on channels 1-16; 17-32 = CC 2 pan on channels 1-16. */
static void faders_default(void)
{
    G.fad_init = 1; G.fad_n = 32;
    memset(G.fad_cc, 0, sizeof G.fad_cc); memset(G.fad_ch, 0, sizeof G.fad_ch);
    memset(G.fad_col, 0, sizeof G.fad_col); memset(G.fad_val, 0, sizeof G.fad_val);
    memset(G.fad_cc_ext, 0, sizeof G.fad_cc_ext); memset(G.fad_ch_ext, 0, sizeof G.fad_ch_ext);
    memset(G.fad_col_ext, 0, sizeof G.fad_col_ext); memset(G.fad_val_ext, 0, sizeof G.fad_val_ext);
    for (int i = 0; i < 32; i++) {
        fad_cc_set(i, (uint8_t)(i < 16 ? 7 : 2));
        fad_ch_set(i, (uint8_t)(i < 16 ? i + 1 : i - 15));
        fad_col_set(i, (uint8_t)(i & 15));
        fad_val_set(i, 100);
    }
}
/* Apply the fixed external-controller assignments to an existing project without
   disturbing faders 33-112 or the stored values/colours of the first 32 slots. */
static bool faders_external_layout(void)
{
    bool changed = false;
    for (int i = 0; i < 32; i++) {
        uint8_t cc = (uint8_t)(i < 16 ? 7 : 2);
        uint8_t ch = (uint8_t)(i < 16 ? i + 1 : i - 15);
        if (i >= G.fad_n) {
            fad_val_set(i, 100);
            fad_col_set(i, (uint8_t)(i & 15));
            G.fad_n = (uint8_t)(i + 1);
            changed = true;
        }
        if (fad_cc_get(i) != cc || fad_ch_get(i) != ch) {
            fad_cc_set(i, cc); fad_ch_set(i, ch);
            changed = true;
        }
    }
    return changed;
}

static void set_defaults(void)
{
    memset(&G, 0, sizeof G);
    steps_clear_all();
    G.bpm = 120; G.swing = 50;
    for (int i = 0; i < RT_MEL_TRACKS; i++) m_cur[i] = 60;
    G.fader_cc7_cleaned = 1;
    G.pat_mute_init = 1;
    G.project_magic = 0x56353650u;
    faders_default();
}

static bool area_blank(void)
{
    const uint32_t *w = (const uint32_t *)store_area;
    for (uint32_t i = 0; i < S2_AREA_SIZE / 4; i++) if (w[i] != 0xFFFFFFFFu) return false;
    return true;
}

static void load_state(void)
{
    set_defaults();
    store2_scan();
    if (store2_has_any()) {
        if (!store2_read(S2_KIND_GLOBAL, &G, sizeof G) || G.project_magic != 0x56353650u) {
            set_defaults();
            if (!store2_erase()) { cat(status_line, "new project err"); return; }
            compact_all();
            return;
        }
        /* v0.56: the old choke-group field is now STACK-only. Discard any
           pre-STACK values (1-8); only the explicit STACK marker survives. */
        for (int rt = 0; rt < RT_TRACKS; rt++) {
            int raw = (G.mgrp[rt >> 1] >> ((rt & 1) * 4)) & 15;
            if (raw != 0 && raw != 9) {
                stack56_set(G.mgrp, rt, false);
                global_dirty = true;
            }
        }
        /* Older global records zero-fill this appended array: L/R is route 0. */
        (void)sonicell_parts_sanitize(G.sonicell_part_route);
        G_saved_sum = g_sum(&G);
        for (int p = 0; p < PATTERNS; p++) {
            uint32_t len = 0;
            const uint8_t *r = store2_ptr(KIND_PAT(p), &len);
            if (r) {
                if (steps_record_load(p, r, len)) steps_saved[p] = (uint16_t)steps_pattern_size(p);
                else { pat_stuck |= (uint32_t)(1u << p); cat(status_line, "FULL"); }
            }
        }
        if (G.bpm < 40 || G.bpm > 300) G.bpm = 120;
        if (G.swing < 50 || G.swing > 75) G.swing = 50;
        G.cur_pat %= PATTERNS;
        for (int rt = 0; rt < RT_TRACKS; rt++) if (*rt_track_level_p(rt) > 127) *rt_track_level_p(rt) = 0;
        if (!G.fad_init) faders_default();
        if (G.pat_knob_banks < 1 || G.pat_knob_banks > 4) G.pat_knob_banks = 2;
        if (G.fad_n > MAXFADERS) G.fad_n = MAXFADERS;
        G.autosave_off &= 1;
        for (int i = 0; i < MAXFADERS; i++) {
            if (fad_ch_get(i) < 1 || fad_ch_get(i) > 16) fad_ch_set(i, 1);
            fad_cc_set(i, fad_cc_get(i) & 127); fad_col_set(i, fad_col_get(i) & 15); fad_val_set(i, fad_val_get(i) & 127);
        }
        if (faders_external_layout()) global_dirty = true;
        return;
    }
    if (!area_blank() && !store2_erase()) { cat(status_line, "new project err"); return; }
    compact_all();
    for (int p = 0; p < PATTERNS; p++) steps_saved[p] = (uint16_t)steps_pattern_size(p);
}

int main(void)
{
    SCB->VTOR = 0x08008000u;
    bk_enable();
    uint32_t stage_before = RTC->BKP2R;             /* the stage the previous run was in (read before anything overwrites it) */
    bool wdog = (RCC->CSR & RCC_CSR_IWDGRSTF) != 0;
    RCC->CSR |= RCC_CSR_RMVF;
    if (wdog) {                                     /* a HANG: the watchdog reset us. Record it; we ARE the restarted app, so just run on. */
        bool dfu;
        crash_record(CRASH_WDOG, 0, 0, 0, 0, 0, 0, RTC->BKP12R, stage_before, &dfu);
        RTC->BKP15R = 0; RTC->BKP16R = stack_low();  /* the previous run's paint is still in RAM: its low point */
        crash_snap.magic = 0;                       /* a hang has no fault frame: an older snapshot must not pose as this one's */
        if (dfu) reboot_to_dfu();                   /* 3 early crashes in a row: update mode, so a bad image can be replaced */
    }
    RTC->BKP0R = 0u;
    mpu_ram_xn();                                   /* RAM is never code: a jump into it faults where it happens */
    dbgmon_init();                                  /* TIM4's canary watchpoint reports here */
    stack_paint();                                /* (after the watchdog record read the previous run's mark) */
    (void)*(volatile const char *)BUILD_TAG;        /* referenced, so --gc-sections keeps the tag in the image */
    crash_stage(ST_BOOT);
    IWDG->KR = 0x5555; IWDG->PR = 4; IWDG->RLR = 1000; IWDG->KR = 0xCCCC; IWDG->KR = 0xAAAA;

    clock_init();
    SysTick_Config(84000u);
    us_clock_init();
    usb_pins_init();
    NVIC_SetPriority(OTG_FS_IRQn, 2);
    oled_init();
    fire_hw_init();
    load_state();
    bank_view_apply();                          /* v0.47 the track view of the bank it starts on */
    /* Always enumerate as the standard FLAME USB-MIDI device. */
    tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
    tusb_init(0, &dev_init);
    /* USB enumeration test: retain the original Jamison v0.49b TinyUSB startup.
       The post-tusb_init GCCFG override is intentionally omitted for this diagnostic build. */
    if (!G.pad_hold_v28) { G.pad_hold = PAD_HOLD_DEFAULT; G.pad_hold_v28 = 1; }   /* v0.28: a save from before the hold-off (or none) gets 20 ms */
    G.pad_hold %= 6;
    G.uni_page %= UNI_PAGES; G.uni_bank &= 3;       /* v0.31 */
    uni_latch_init(uni_lat);
    for (int p = 0; p < UNI_PAGES; p++) uni_values_reset(p);   /* knobs at their start values, toggles off */
    kc_init_copies();                               /* v0.29: the per-section knob banks start as the STEP ones */
    memset(kb_val, 64, sizeof kb_val);
    crash_load(&crash_boot);
    if (crash_boot.valid) cat(status_line, crash_boot.cause == CRASH_WDOG ? "WDOG RST" : "FAULT RST");   /* the header's status slot */
    {   /* v0.39: the crash record in flash (see crash_rec) */
        uint32_t len = 0;
        const uint8_t *r = store2_ptr(KIND_CRASH, &len);
        crash_rec_t f;
        bool have = r && len == sizeof f;
        if (have) memcpy(&f, r, sizeof f);
        have = have && f.magic == CRASH_REC_MAGIC;
        if (have) crash_rec = f;
        if (crash_boot.valid) {                     /* a crash in the registers: flash gets it unless it holds it already */
            crash_rec_t now = {CRASH_REC_MAGIC, {0}};
            memcpy(now.w, &crash_boot.valid, sizeof now.w);
            if (!have || memcmp(&f, &now, sizeof now)) { crash_rec = now; crash_pend = true; saver_start(); save_aux_only = true; }
        } else if (have && f.w[0] == 1) memcpy(&crash_boot.valid, f.w, sizeof f.w);   /* the registers lost it: flash's copy */
    }

    uint32_t next_beat = 0;
    uint32_t next_knobs = 0, next_draw = 0, dfu_at = 0, next_anim = 0;
    for (;;) {
        IWDG->KR = 0xAAAA;
        uint32_t now = us_now();
        if (loop_last_us) { uint32_t dl = now - loop_last_us; if (dl > loop_max_us) loop_max_us = dl; }   /* v0.31: the longest pass (07) */
        loop_last_us = now;
        if ((int32_t)(ms_ticks - next_beat) >= 0) { next_beat = ms_ticks + 1000; RTC->BKP12R = ms_ticks; }   /* uptime, for a watchdog record */
        crash_stage(ST_USB);
        tud_task();
        midi_task(now);
        /* Enforce SonicCell Performance ownership once per USB-MIDI connection.
           A reconnect clears the latch so the host can receive the settings again. */
        static bool sonicell_sources_sent;
        if (tud_midi_mounted()) {
            if (!sonicell_sources_sent) {
                uint8_t sysex[SONICELL_SOURCE_MESSAGES_MAX];
                size_t sysex_n = sonicell_mfx_sources_build(sysex, sizeof sysex, 0x10u);
                if (sysex_n) midi_sendn(sysex, (int)sysex_n);
                sonicell_effect_param_request_bank(sonicell_selected_section);
                /* Restore the saved 16-Part output matrix after the Performance effect sources. */
                uint8_t routes_sysex[SONICELL_PART_ROUTES_MAX];
                size_t routes_n = sonicell_part_routes_build(routes_sysex, sizeof routes_sysex,
                                                              0x10u, G.sonicell_part_route);
                if (routes_n) midi_sendn(routes_sysex, (int)routes_n);
                sonicell_sources_sent = sysex_n != 0u && routes_n != 0u;
            }
        } else {
            sonicell_sources_sent = false;
            for(unsigned section=0;section<SONICELL_SECTION_COUNT;section++) {
                sonicell_effect_type_valid[section]=false;
                sonicell_effect_type_requested[section]=false;
                sonicell_effect_param_invalidate(section);
            }
        }

        if (ext_clock && ms_ticks - ext_last_ms > 500) { ext_clock = false; if (ext_playing) stop(false); dirty = true; }

        if (count_in_active) {
            uint32_t elapsed = now - count_in_start_us;
            uint32_t beat = count_in_beat_us ? count_in_beat_us : 500000u;
            if (elapsed >= 3u * beat) start(now);
            else {
                unsigned n = 3u - (unsigned)(elapsed / beat);
                static unsigned shown = 0;
                if (n != shown) {
                    shown = n;
                    status_brief(n == 3 ? "REC IN 3" : n == 2 ? "REC IN 2" : "REC IN 1");
                }
            }
        }

        crash_stage(ST_SEQ);
        if (playing) {
            /* step boundaries on the straight grid; swing delays only odd steps' notes;
               6 clock ticks per step anchored to each boundary (no drift) */
            if ((int32_t)(now - grid_us) >= 0) {
                if (pending >= 0) { play_step((uint32_t)pending, now); }
                step_start_us = grid_us;
                grid_us += step_us();
                if ((int32_t)(now - grid_us) > 0) { step_start_us = now; grid_us = now + step_us(); }
                pending = (int)gstep;
                gstep++;
                clock_k = 0;
            }
            if (pending >= 0 && (int32_t)(now - (step_start_us + ((pending & 1) ? swing_us() : 0))) >= 0) {
                play_step((uint32_t)pending, now);
                pending = -1;
            }
            if (G.clock_out && clock_k < 6 && (int32_t)(now - (step_start_us + (uint32_t)clock_k * step_us() / 6)) >= 0) {
                midi_send1(0xF8);
                clock_k++;
            }
        }
        crash_stage(ST_QUEUES);
        timing_poll(now, false);
        for (int i = 0; i < NOFFS; i++)
            if (offs[i].live && (int32_t)(now - offs[i].at_us) >= 0) { batch_add((uint8_t)(0x80 | offs[i].chan), offs[i].note, 0); offs[i].live = false; }
        for (int i = 0; i < NRATQ; i++)
            if (ratq[i].tk1 && (int32_t)(now - ratq[i].at_us) >= 0) {
                seq_note_on(ratq[i].chan, ratq[i].note, ratq[i].vel);
                add_off(ratq[i].note, ratq[i].chan, now + ratq[i].gate_us, ratq[i].tk1);
                ratq[i].tk1 = 0;
            }
        batch_flush();

        crash_stage(ST_EVENTS);
        handle_events(now);

        crash_stage(ST_GATES);
        /* (v0.31r: the idle light start that lived here is gone with the shows; nothing lights the pads by itself) */

        if (ctl_lazy_due(save_lazy_due, ms_ticks) && !playing && !ext_playing) {   /* settings changed while stopped */
            save_lazy_due = 0;
            if ((global_dirty || (pat_dirty & ~pat_stuck)) && !save_due && !save_run) save_due = ms_ticks ? ms_ticks : 1;
        }
        if (save_due && (int32_t)(ms_ticks - save_due) >= 0 && G.autosave_off && !save_force) {
            save_due = 0;                           /* AUTOSAVE off: the change stays marked (*) until SAVE NOW */
            if (crash_pend && !save_run) { saver_start(); save_aux_only = true; }   /* retry a failed crash-record write alone */
        }
        if ((save_due && (int32_t)(ms_ticks - save_due) >= 0) || (save_waiting_compact && !playing && !ext_playing && !save_run))
            saver_start();
        {
            /* flash writes stall the CPU briefly (and a lights slice takes time): never right before a step or a swung note is due */
            bool quiet = true;
            if (playing) {
                uint32_t nxt = grid_us;
                if (pending >= 0) { uint32_t d2 = step_start_us + ((pending & 1) ? swing_us() : 0); if ((int32_t)(d2 - nxt) < 0) nxt = d2; }
                quiet = (int32_t)(nxt - now) > 1500;
            } else if (ext_playing && ext_step_len) {   /* external clock: the odd step comes at (swing: after) half a pair, the next even one a pair on */
                uint32_t nxt = ext_even_at + (ext_odd_due ? ext_step_len : 2 * ext_step_len);
                quiet = (int32_t)(nxt - now) > 1500;    /* (an odd step that is due but swung late: not quiet until it plays) */
            }
            crash_stage(ST_SAVER);
            saver_poll(quiet);
            uni_poll(quiet);                        /* v0.31: a host page write, streamed into flash */
        }
        crash_stage(ST_KNOBS);
        if ((int32_t)(ms_ticks - next_knobs) >= 0) { next_knobs = ms_ticks + 5; fire_knobs_poll(); }

        if ((int32_t)(ms_ticks - next_anim) >= 0) { next_anim = ms_ticks + 150; dirty = true; }   /* pulses + blinks */
        status_brief_tick();
        crash_stage(ST_PAINT);
        if (dirty) paint();
        crash_stage(ST_RENDER);
        oled_busy();
        if (dirty && (int32_t)(ms_ticks - next_draw) >= 0) {
            render();
            if (oled_flush()) { dirty = false; next_draw = ms_ticks + 33; }
        }

        crash_stage(ST_TAIL);
        if (dfu_requested && !dfu_at) dfu_at = ms_ticks + 50;
        if (dfu_at && (int32_t)(ms_ticks - dfu_at) >= 0) reboot_to_dfu();
    }
}
