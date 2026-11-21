/* tas_bridge.c -- a TAS harness: scripted, recorded and rigged play.
 *
 * The harness answers one question asked from outside the process -- "what
 * is the game doing, and how do I drive it" -- with files and one hook:
 *
 *   RECOMP_TAS_STATUS  a JSON line, rewritten a few times a second: frame
 *                      count, pad state, RNG state, what is being recorded.
 *   RECOMP_TAS_CMDS    lines appended by the driver are read every frame or
 *                      two: press, hold, axis, release, seed, shot, script,
 *                      record, status, quit.
 *   RECOMP_TAS_SCRIPT  a frame-indexed input timeline, played back at
 *                      exactly the frames it names.
 *   RECOMP_TAS_RECORD  one line per frame with the pad state the title
 *                      actually read -- a human session that replays.
 *   RECOMP_TAS_SEED    the value the CRT rand() starts from.
 *
 * Frames are completed swaps (xbox_Nv2aFrameCount), the same thing the
 * title paces itself on, so "frame 120" means the same thing to the harness
 * and the game. Input is written into the finished report by the
 * usb_gamepad_override seam, so every reader -- native XAPI polling, the
 * USB worker, control-pipe GET_REPORT -- sees the scripted pad.
 *
 * The RNG rig wraps the title's CRT rand (sub_001F9A1F, MSVC layout: state
 * at [per-thread data + 0x14]). It pins the seed and logs how often the
 * game draws numbers. If the engine turns out to keep its own generator,
 * this wrapper -- and its caller log -- is where the trail starts.
 *
 * Off unless configured: with no RECOMP_TAS_* variables the harness costs
 * one branch per pad report and one integer increment per frame.
 */
#include "tas_bridge.h"

#include "vclock.h"

#include "recomp/gen/recomp_funcs.h"
#include "usb_gamepad.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

/* Seams the toolkit exposes for exactly this purpose. */
extern void (*usb_gamepad_override)(int pad, uint8_t *report);
extern void (*xbox_frame_flip_hook)(uint32_t flips);
extern uint32_t xbox_Nv2aFrameCount(void);

/* The title's CRT, reached through the generated code. sub_001F9A1F is
 * rand(); sub_001FBAA5 is __getptd, leaving the per-thread-data pointer in
 * g_eax. Both run on guest threads, which own their RECOMP_TLS registers. */
extern void sub_001F9A1F_gen(void);
extern void sub_001FBAA5(void);

/* ------------------------------------------------------------------ */
/* state                                                              */

#define TAS_MAX_EVENTS 4096

typedef struct {
    uint32_t at, end;        /* frames when ms==0, milliseconds when ms==1;
                                end==0 means open-ended */
    uint8_t  digital;        /* OR-ed into report byte 2                  */
    uint8_t  stick;          /* full-throw axes, toolkit stick mask       */
    uint8_t  ab;             /* bitmask of analog buttons, bit n = byte 4+n */
    uint8_t  ab_val;         /* value those buttons read (default 0xFF)   */
    uint8_t  ab8[8];         /* full states: all eight analog bytes       */
    uint8_t  ax_mask;        /* bit 0..3 set: LX LY RX RY written         */
    int16_t  ax[4];          /* LX LY RX RY                               */
    uint8_t  full;           /* 1: replace the whole state (record lines) */
    uint8_t  ms;             /* 1: at/end count milliseconds, not frames  */
} TasEvent;

static SRWLOCK   tas_lock = SRWLOCK_INIT;
static TasEvent  s_events[TAS_MAX_EVENTS];
static int       s_event_count;
static int       s_own_pad;        /* a full-state script owns pad 0       */
static int       s_event_ms;       /* event-dialect lines count ms         */
static uint32_t  s_ms0;            /* GetTickCount at tas_init: the host    */
                                   /* wall stamp the session records from   */

/* Milliseconds of the guest's own elapsed time. This is the VIRTUAL clock
 * (vclock.h): one step per delivered vblank grain, identical every run --
 * with the host wall clock, host scheduling jitter would leak into the
 * title's pacing and a replay of a recorded ride would diverge in physics
 * after a couple of minutes. The script dialect, the record's ms stamps and
 * the status clock all read the same virtual timeline, so a session and its
 * replay are measured on one ruler from boot. */
static uint32_t tas_now_ms(void)
{
    return vt_ms32();
}

static struct {                    /* last state the harness put out       */
    uint8_t digital, ab[8];
    int16_t ax[4];
} s_last;

/* configuration */
static char s_script_spec[1024];
static char s_cmd_path[1024];
static char s_status_path[1024];
static char s_record_path[1024];
static char s_capture_prefix[1024];
static int  s_record_on;           /* toggled live by the record command   */
static int  s_record_env;          /* RECOMP_TAS_RECORD was given          */
static volatile LONG s_force_status;

/* rng rig */
static uint32_t s_seed_forced;
static volatile LONG s_seed_pending;
static volatile LONG s_rand_calls;
static volatile uint32_t s_rand_state;

/* shots */
static uint32_t s_shot_arm;        /* frame to create the flag file        */
static uint32_t s_shot_end;        /* frame to delete it again             */

/* command file cursor and last command, for the status line */
static long s_cmd_consumed;
static char s_last_cmd[96];

/* status cadence */
static unsigned long s_status_last_ms;
static double s_ema_flip_ms;
static unsigned long s_last_flip_ms;

static void tas_log(const char *fmt, ...)
{
    va_list ap;
    fputs("[TAS] ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
}

/* ------------------------------------------------------------------ */
/* parsing                                                            */

static int axis_index(const char *name, size_t n)
{
    /* LX LY RX RY, event field order */
    if (n == 2 && (name[0] | 0x20) == 'l' && (name[1] | 0x20) == 'x') return 0;
    if (n == 2 && (name[0] | 0x20) == 'l' && (name[1] | 0x20) == 'y') return 1;
    if (n == 2 && (name[0] | 0x20) == 'r' && (name[1] | 0x20) == 'x') return 2;
    if (n == 2 && (name[0] | 0x20) == 'r' && (name[1] | 0x20) == 'y') return 3;
    return -1;
}

/* One script line. Three dialects:
 *
 *   f <n> D=<hex> A=<b0,...,b7> LX=<d> LY=<d> RX=<d> RY=<d>
 *       a full pad state from frame n on -- the original record format,
 *       still fine when the title's frame rate is pinned.
 *
 *   k <ms> D=<hex> A=<b0,...,b7> LX=<d> LY=<d> RX=<d> RY=<d>
 *       the same, dated in milliseconds of emulated time since the
 *       harness came up. RECOMP_TAS_RECORD writes this dialect now: the
 *       title runs unlocked, so recorded sessions no longer replay
 *       correctly against frame numbers alone.
 *
 *   <n>[-<m>] <button>[+<button>...][:<count>] [a=<0..255>] [lx=<-1..1>] ...
 *       an event over a frame range (ms range after "units ms"), or an
 *       open-ended level when only axes are named. Buttons use the
 *       toolkit's names (a, b, start, lleft...). Trailing text after '#'
 *       is a comment.
 *
 * A "units ms"/"units frames" line switches the dialect the bare-number
 * event lines count in; full states pick their unit from their own
 * prefix (f=frames, k=ms). */
static int tas_parse_line(const char *p, TasEvent *out)
{
    memset(out, 0, sizeof *out);

    while (*p == ' ' || *p == '\t') p++;
    if (!*p || *p == '#')
        return 0;

    /* "units ms" / "units frames": sets the event dialect's unit. */
    if ((p[0] | 0x20) == 'u'
        && (p[1] | 0x20) == 'n' && (p[2] | 0x20) == 'i'
        && (p[3] | 0x20) == 't' && (p[4] | 0x20) == 's') {
        p += 5;
        while (*p == ' ' || *p == '\t') p++;
        if ((p[0] | 0x20) == 'm' && (p[1] | 0x20) == 's')
            s_event_ms = 1;
        else if ((p[0] | 0x20) == 'f')   /* frames */
            s_event_ms = 0;
        return 0;
    }

    if ((p[0] == 'f' || p[0] == 'F' || p[0] == 'k' || p[0] == 'K')
        && (p[1] == ' ' || p[1] == '\t')) {
        char *end;
        out->full = 1;
        out->ms = (p[0] | 0x20) == 'k';
        out->at = (uint32_t)strtoul(p + 2, &end, 10);
        if (end == p + 2)
            return 0;
        p = end;
        while (*p) {
            while (*p == ' ' || *p == '\t' || *p == ',') p++;
            if (!*p || *p == '#')
                break;
            if ((p[0] == 'D' || p[0] == 'd') && p[1] == '=') {
                out->digital = (uint8_t)strtoul(p + 2, &end, 16);
                p = end;
            } else if ((p[0] == 'A' || p[0] == 'a') && p[1] == '=') {
                const char *q = p + 2;
                int i;
                for (i = 0; i < 8; i++) {
                    unsigned long v = strtoul(q, &end, 16);
                    if (end == q)
                        break;
                    out->ab8[i] = (uint8_t)v;
                    q = end;
                    if (*q == ',')
                        q++;
                }
                p = q;
            } else if (((p[0] | 0x20) == 'l' || (p[0] | 0x20) == 'r')
                       && p[2] == '=') {
                int idx = axis_index(p, 2);
                if (idx < 0)
                    break;
                out->ax[idx] = (int16_t)strtol(p + 3, &end, 10);
                out->ax_mask |= (uint8_t)(1u << idx);
                p = end;
            } else {
                break;
            }
        }
        return 1;
    }

    /* Event dialect. */
    {
        char *end;
        out->ms = (uint8_t)s_event_ms;
        out->at = (uint32_t)strtoul(p, &end, 10);
        if (end == p)
            return 0;
        p = end;
        if (*p == '-') {
            out->end = (uint32_t)strtoul(p + 1, &end, 10);
            p = end;
        }
        while (*p && *p != '#') {
            size_t n;
            uint8_t dig = 0, ana = 0, st = 0;
            int idx;
            while (*p == ' ' || *p == '\t') p++;
            if (!*p || *p == '#')
                break;
            /* Other pads pass through untouched; accept and ignore the prefix. */
            if ((*p == 'p' || *p == 'P') && p[1] >= '1' && p[1] <= '4'
                && p[2] == '-') {
                p += 3;
                while (*p && *p != ' ' && *p != '\t' && *p != '#')
                    p++;
                continue;
            }
            n = strcspn(p, " \t#+=:");
            idx = axis_index(p, n);
            if (idx >= 0 && p[n] == '=') {
                /* Axis level, as a fraction of full throw. */
                out->ax[idx] = (int16_t)(strtod(p + n + 1, &end) * 32767.0);
                out->ax_mask |= (uint8_t)(1u << idx);
                p = end;
                continue;
            }
            if (idx < 0 && p[n] == '='
                && usb_gamepad_button_bits(p, n, &dig, &ana, &st) && ana) {
                /* Analog button with a value: "a=200", "rt=128". */
                out->ab |= ana;
                out->ab_val = (uint8_t)strtoul(p + n + 1, &end, 10);
                p = end;
                continue;
            }
            if (p[n] == ':' && usb_gamepad_button_bits(p, n, &dig, &ana, &st)) {
                /* <button>:<frames> -- press that long. */
                out->digital |= dig;
                out->ab |= ana;
                if (ana)
                    out->ab_val = 0xFF;
                out->stick |= st;
                out->end = out->at + (uint32_t)strtoul(p + n + 1, &end, 10) - 1;
                p = end;
                continue;
            }
            if (usb_gamepad_button_bits(p, n, &dig, &ana, &st)) {
                out->digital |= dig;
                out->ab |= ana;
                if (ana)
                    out->ab_val = 0xFF;
                out->stick |= st;
                p += n;
                continue;
            }
            /* Unknown word: skip it, one warning per session. */
            {
                static int warned;
                if (!warned) {
                    warned = 1;
                    tas_log("unrecognised word \"%.16s\" in a script line", p);
                }
                p += n ? n : 1;
            }
        }
        if (!out->end && !out->ax_mask && !out->digital && !out->ab && !out->stick)
            return 0;
        /* Buttons without a range press for 3 frames; axis-only lines are
         * levels and run until another line changes them. */
        if (!out->end && (out->digital || out->ab || out->stick))
            out->end = out->at + 2;
        return 1;
    }
}

static void tas_parse_script(const char *text)
{
    char line[512];

    s_event_count = 0;
    s_own_pad = 0;
    while (*text) {
        TasEvent ev;
        size_t l = 0;
        while (*text && *text != '\n' && *text != '\r' && l < sizeof line - 1)
            line[l++] = *text++;
        line[l] = 0;
        while (*text == '\n' || *text == '\r')
            text++;
        if (tas_parse_line(line, &ev)) {
            if (s_event_count >= TAS_MAX_EVENTS) {
                tas_log("script too long, keeping the first %d events",
                        TAS_MAX_EVENTS);
                break;
            }
            if (ev.full)
                s_own_pad = 1;
            s_events[s_event_count++] = ev;
        }
    }
    tas_log("script: %d event(s), owns pad=%d", s_event_count, s_own_pad);
}

/* ------------------------------------------------------------------ */
/* apply                                                              */

/* Build the state the title should read this frame. Returns 1 when the
 * harness owns the pad this frame, 0 to pass the host report through. */
static int tas_state_at(uint32_t frame, uint32_t now_ms, uint8_t *out_report)
{
    int i, j, owned = 0;
    uint8_t digital = 0, ab[8], stick = 0;
    int16_t ax[4];

    memset(ab, 0, sizeof ab);
    memcpy(ax, s_last.ax, sizeof ax);   /* untouched axes keep reporting */

    AcquireSRWLockShared(&tas_lock);
    for (i = 0; i < s_event_count; i++) {
        const TasEvent *ev = &s_events[i];
        uint32_t pos = ev->ms ? now_ms : frame;
        if (pos < ev->at)
            continue;
        if (ev->end && pos > ev->end)
            continue;
        if (ev->full) {
            digital = ev->digital;
            stick = ev->stick;
            for (j = 0; j < 8; j++)
                ab[j] = ev->ab8[j];
            /* A full state replaces the whole pad. Recorded k/f lines carry
             * all four stick axes; honour only the axes the line actually
             * parsed so an old dialect that omits them falls back to the
             * previous state instead of snapping to center. */
            for (j = 0; j < 4; j++)
                if (ev->ax_mask & (1u << j))
                    ax[j] = ev->ax[j];
            owned = 1;
            continue;
        }
        digital |= ev->digital;
        stick |= ev->stick;
        for (j = 0; j < 8; j++)
            if (ev->ab & (1u << j))
                ab[j] = ev->ab_val;
        for (j = 0; j < 4; j++)
            if (ev->ax_mask & (1u << j))
                ax[j] = ev->ax[j];
        owned = 1;
    }
    ReleaseSRWLockShared(&tas_lock);

    if (!owned)
        return 0;

    /* Menu deadzone on playback: host sticks rest a percent or three off
     * center, and a replay feeds those resting values back on the same
     * wall-clock schedule. Menus read a resting stick as a slow aim cursor
     * (the reported "weird down button"), and no human input is anywhere
     * that small, so snap rest values to exact zero. Racing steers far
     * beyond it, so recorded driving is untouched. */
    for (i = 0; i < 4; i++)
        if (ax[i] < 1500 && ax[i] > -1500)
            ax[i] = 0;

    out_report[2] = digital;
    out_report[3] = 0;
    memcpy(out_report + 4, ab, 8);
    for (i = 0; i < 4; i++) {
        out_report[12 + i * 2]     = (uint8_t)(ax[i] & 0xFF);
        out_report[12 + i * 2 + 1] = (uint8_t)((ax[i] >> 8) & 0xFF);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* recording                                                          */

static void tas_record_frame(uint32_t frame, const uint8_t *report, int owned)
{
    static uint32_t last_ms = (uint32_t)-1;
    static uint8_t last_report[18];
    FILE *f;
    uint32_t now;

    if ((!s_record_on && !s_record_env) || !s_record_path[0])
        return;
    now = tas_now_ms();
    if (last_ms != (uint32_t)-1 && now == last_ms)
        return;                       /* the clock ticked nowhere this ms    */
    if (last_ms != (uint32_t)-1 && !memcmp(report + 2, last_report, 18))
        return;                       /* nothing moved since the last line */

    f = fopen(s_record_path, "a");
    if (!f)
        return;
    fprintf(f, "k %u D=%02X A=%02X,%02X,%02X,%02X,%02X,%02X,%02X,%02X "
               "LX=%d LY=%d RX=%d RY=%d%s\n",
            now, report[2], report[4], report[5], report[6], report[7],
            report[8], report[9], report[10], report[11],
            (int16_t)(report[12] | (report[13] << 8)),
            (int16_t)(report[14] | (report[15] << 8)),
            (int16_t)(report[16] | (report[17] << 8)),
            (int16_t)(report[18] | (report[19] << 8)),
            owned ? "" : " # host");
    fclose(f);
    last_ms = now;
    memcpy(last_report, report + 2, 18);
}

/* ------------------------------------------------------------------ */
/* screenshots                                                        */

/* One BMP per completed frame while <prefix>.flag exists, written by the
 * existing fb_present capture. Arming for two frames produces one file at
 * the next present and cleans up after itself. */
static void tas_shot_tick(uint32_t frame)
{
    char path[1100];

    if (s_shot_end && frame >= s_shot_end) {
        snprintf(path, sizeof path, "%s.flag", s_capture_prefix);
        DeleteFileA(path);
        s_shot_end = 0;
        tas_log("shot written to %s-*.bmp", s_capture_prefix);
    }
    if (s_shot_arm && frame >= s_shot_arm) {
        FILE *f;
        snprintf(path, sizeof path, "%s.flag", s_capture_prefix);
        f = fopen(path, "wb");
        if (f)
            fclose(f);
        s_shot_arm = 0;
        s_shot_end = frame + 2;
    }
}

/* ------------------------------------------------------------------ */
/* status                                                             */

static void tas_write_status(uint32_t frame)
{
    char pad_hex[64];
    unsigned long now;
    FILE *f;

    if (!s_status_path[0])
        return;
    now = GetTickCount();
    if (s_last_flip_ms) {
        unsigned long dt = now - s_last_flip_ms;
        if (dt && dt < 500)
            s_ema_flip_ms = s_ema_flip_ms ? s_ema_flip_ms * 0.9 + dt * 0.1
                                          : (double)dt;
    }
    s_last_flip_ms = now;
    if (now - s_status_last_ms < 250 && !s_force_status)
        return;
    s_status_last_ms = now;

    AcquireSRWLockShared(&tas_lock);
    snprintf(pad_hex, sizeof pad_hex,
             "%02X:%02X,%02X,%02X,%02X,%02X,%02X,%02X,%02X:%d,%d,%d,%d",
             s_last.digital, s_last.ab[0], s_last.ab[1], s_last.ab[2],
             s_last.ab[3], s_last.ab[4], s_last.ab[5], s_last.ab[6],
             s_last.ab[7], s_last.ax[0], s_last.ax[1], s_last.ax[2],
             s_last.ax[3]);
    ReleaseSRWLockShared(&tas_lock);

    f = fopen(s_status_path, "w");
    if (!f)
        return;
    fprintf(f, "{\"frame\":%u,\"fps\":%.1f,\"t_ms\":%lu,\"tas_ms\":%u,"
               "\"pad0\":\"%s\",\"rand_calls\":%ld,\"rand_state\":%u,"
               "\"seed\":%u,\"seed_pending\":%ld,\"recording\":%d,"
               "\"events\":%d,\"own\":%d,\"last_cmd\":\"%.90s\"}\n",
            frame, s_ema_flip_ms > 0.5 ? 1000.0 / s_ema_flip_ms : 0.0,
            now, tas_now_ms(), pad_hex, (long)s_rand_calls, s_rand_state,
            s_seed_forced, (long)s_seed_pending,
            s_record_on || s_record_env, s_event_count, s_own_pad,
            s_last_cmd);
    fclose(f);
    s_force_status = 0;
}

/* ------------------------------------------------------------------ */
/* commands                                                           */

/* Parse "<spec>" as the tail of an event line dated at the next frame. */
static int tas_cmd_event(const char *spec, TasEvent *ev)
{
    char line[280];
    snprintf(line, sizeof line, "%u %s", xbox_Nv2aFrameCount() + 2, spec);
    return tas_parse_line(line, ev);
}

static void tas_cmd_push(TasEvent ev)
{
    AcquireSRWLockExclusive(&tas_lock);
    if (s_event_count < TAS_MAX_EVENTS)
        s_events[s_event_count++] = ev;
    ReleaseSRWLockExclusive(&tas_lock);
}

static void tas_cmd_release(const char *what)
{
    int i;
    uint8_t mask_dig = 0, mask_ab = 0, mask_st = 0, ax_mask = 0;

    if (!strcmp(what, "all")) {
        AcquireSRWLockExclusive(&tas_lock);
        s_event_count = 0;
        s_own_pad = 0;
        ReleaseSRWLockExclusive(&tas_lock);
        return;
    }
    {
        uint8_t dig = 0, ana = 0, st = 0;
        int idx = axis_index(what, strlen(what));
        if (idx >= 0)
            ax_mask = (uint8_t)(1u << idx);
        else if (usb_gamepad_button_bits(what, strlen(what), &dig, &ana, &st)) {
            mask_dig = dig;
            mask_ab = ana;
            mask_st = st;
        } else {
            tas_log("release: unknown \"%s\"", what);
            return;
        }
    }
    AcquireSRWLockExclusive(&tas_lock);
    for (i = 0; i < s_event_count; i++) {
        TasEvent *ev = &s_events[i];
        if (ev->end)
            continue;                 /* bounded presses end on their own */
        ev->digital &= (uint8_t)~mask_dig;
        ev->ab &= (uint8_t)~mask_ab;
        ev->stick &= (uint8_t)~mask_st;
        ev->ax_mask &= (uint8_t)~ax_mask;
    }
    ReleaseSRWLockExclusive(&tas_lock);
}

/* EnumWindows callback: close the first visible top-level window of this
 * process, which is the framebuffer window. */
static BOOL CALLBACK tas_quit_enum(HWND hwnd, LPARAM lParam)
{
    DWORD pid = 0;
    (void)lParam;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId() && GetWindow(hwnd, GW_OWNER) == NULL
        && IsWindowVisible(hwnd)) {
        tas_log("quit: posting WM_CLOSE to hwnd %p", (void *)(uintptr_t)hwnd);
        PostMessageA(hwnd, WM_CLOSE, 0, 0);
        return FALSE;
    }
    return TRUE;
}

static void tas_quit(void)
{
    if (!EnumWindows(tas_quit_enum, 0))
        tas_log("quit: enumeration stopped, WM_CLOSE posted above");
    /* If no window matched, the driver still holds the process handle and
     * can end it; posting blindly again would only find the same nothing. */
}

static void tas_poll_cmds(uint32_t frame)
{
    FILE *f;
    int c;
    static char pending[256];
    static size_t npending;
    static unsigned long last_poll;

    if (!s_cmd_path[0])
        return;
    {
        unsigned long now = GetTickCount();
        if (last_poll && now - last_poll < 30)
            return;                   /* the driver does not type faster */
        last_poll = now;
    }
    f = fopen(s_cmd_path, "rb");
    if (!f)
        return;
    if (fseek(f, s_cmd_consumed, SEEK_SET) != 0) {
        fclose(f);
        return;
    }
    while ((c = fgetc(f)) != EOF) {
        s_cmd_consumed++;
        if (c != '\n' && c != '\r') {
            if (npending < sizeof pending - 1)
                pending[npending++] = (char)c;
            continue;
        }
        if (!npending)
            continue;
        {
            char line[280];
            char cmd[32] = "";
            char arg[240] = "";
            char *sp;
            pending[npending] = 0;
            snprintf(line, sizeof line, "%s", pending);
            npending = 0;
            sp = strchr(line, ' ');
            if (sp) {
                size_t cl = (size_t)(sp - line);
                if (cl >= sizeof cmd)
                    cl = sizeof cmd - 1;
                memcpy(cmd, line, cl);
                cmd[cl] = 0;
                snprintf(arg, sizeof arg, "%s", sp + 1);
            } else {
                snprintf(cmd, sizeof cmd, "%s", line);
            }
            tas_log("cmd \"%s\"", line);
            snprintf(s_last_cmd, sizeof s_last_cmd, "%.90s", line);

            if (!strcmp(cmd, "press")) {
                TasEvent ev;
                if (tas_cmd_event(arg[0] ? arg : "a", &ev))
                    tas_cmd_push(ev);
            } else if (!strcmp(cmd, "hold")) {
                TasEvent ev;
                if (tas_cmd_event(arg[0] ? arg : "a", &ev)) {
                    ev.end = 0;       /* hold until release */
                    tas_cmd_push(ev);
                }
            } else if (!strcmp(cmd, "axis")) {
                TasEvent ev;
                if (tas_cmd_event(arg[0] ? arg : "lx=0", &ev))
                    tas_cmd_push(ev);
            } else if (!strcmp(cmd, "release")) {
                tas_cmd_release(arg[0] ? arg : "all");
            } else if (!strcmp(cmd, "seed")) {
                s_seed_forced = (uint32_t)strtoul(arg, NULL, 0);
                InterlockedExchange(&s_seed_pending, 1);
                tas_log("seed %u queued (applies at the next rand call)",
                        s_seed_forced);
            } else if (!strcmp(cmd, "shot")) {
                if (s_capture_prefix[0])
                    s_shot_arm = frame + 1;
                else
                    tas_log("shot: no RECOMP_FB_CAPTURE prefix at boot");
            } else if (!strcmp(cmd, "script")) {
                const char *spec = arg;
                static char buf[262144];
                FILE *sf;
                if (spec[0] == '@')
                    spec++;
                sf = fopen(spec, "rb");
                if (!sf) {
                    tas_log("script: cannot open %s", spec);
                } else {
                    size_t n = fread(buf, 1, sizeof buf - 1, sf);
                    fclose(sf);
                    buf[n] = 0;
                    AcquireSRWLockExclusive(&tas_lock);
                    tas_parse_script(buf);
                    ReleaseSRWLockExclusive(&tas_lock);
                }
            } else if (!strcmp(cmd, "record")) {
                s_record_on = !strcmp(arg, "on") || !strcmp(arg, "1");
                tas_log("record %s", s_record_on ? "on" : "off");
            } else if (!strcmp(cmd, "status")) {
                s_force_status = 1;
            } else if (!strcmp(cmd, "quit")) {
                tas_quit();
            } else {
                tas_log("unknown command \"%s\"", cmd);
            }
        }
    }
    fclose(f);
}

/* ------------------------------------------------------------------ */
/* hooks                                                              */

static void tas_frame_flip(uint32_t flips)
{
    tas_poll_cmds(flips);
    tas_shot_tick(flips);
    tas_write_status(flips);
}

static void tas_override(int pad, uint8_t *report)
{
    uint8_t scratch[20];
    uint32_t frame;
    int owned;

    if (pad != 0)
        return;
    frame = xbox_Nv2aFrameCount();
    owned = tas_state_at(frame, tas_now_ms(), scratch);
    if (owned) {
        memcpy(report, scratch, 20);
        report[0] = 0;
        report[1] = 20;
        s_last.digital = scratch[2];
        memcpy(s_last.ab, scratch + 4, 8);
        memcpy(s_last.ax, scratch + 12, 8);
    }
    tas_record_frame(frame, report, owned);
}

/* ------------------------------------------------------------------ */
/* the RNG rig                                                        */

void sub_001F9A1F(void)                 /* CRT rand, wrapped */
{
    if (InterlockedExchange(&s_seed_pending, 0)) {
        sub_001FBAA5();                 /* per-thread data in g_eax */
        if (g_eax) {
            MEM32(g_eax + 0x14) = s_seed_forced;
            s_rand_state = s_seed_forced;
            tas_log("rand seeded to %u on thread %lu",
                    s_seed_forced, GetCurrentThreadId());
        }
    }
    if (s_rand_calls < 24) {
        uint32_t prev = 0;
        sub_001FBAA5();
        if (g_eax)
            prev = MEM32(g_eax + 0x14);
        tas_log("rand #%ld state=%u caller=%08X thread=%lu",
                (long)(s_rand_calls + 1), prev, MEM32(g_esp),
                GetCurrentThreadId());
    }
    InterlockedIncrement(&s_rand_calls);
    sub_001F9A1F_gen();
    /* Track the state so the status line shows whether the title draws from
     * one stream or several threads interleave theirs. */
    sub_001FBAA5();
    if (g_eax)
        s_rand_state = MEM32(g_eax + 0x14);
}

/* ------------------------------------------------------------------ */
/* init                                                               */

void tas_init(void)
{
    const char *spec;

    s_ms0 = GetTickCount();           /* the session clock starts here */

    spec = getenv("RECOMP_FB_CAPTURE");
    if (spec && *spec)
        snprintf(s_capture_prefix, sizeof s_capture_prefix, "%s", spec);

    spec = getenv("RECOMP_TAS_CMDS");
    if (spec && *spec)
        snprintf(s_cmd_path, sizeof s_cmd_path, "%s", spec);

    spec = getenv("RECOMP_TAS_STATUS");
    if (spec && *spec)
        snprintf(s_status_path, sizeof s_status_path, "%s", spec);

    spec = getenv("RECOMP_TAS_RECORD");
    if (spec && *spec) {
        snprintf(s_record_path, sizeof s_record_path, "%s", spec);
        s_record_env = 1;
    }

    spec = getenv("RECOMP_TAS_SEED");
    if (spec && *spec) {
        s_seed_forced = (uint32_t)strtoul(spec, NULL, 0);
        InterlockedExchange(&s_seed_pending, 1);
    }

    spec = getenv("RECOMP_TAS_SCRIPT");
    if (spec && *spec) {
        static char buf[262144];
        snprintf(s_script_spec, sizeof s_script_spec, "%s", spec);
        if (spec[0] == '@') {
            FILE *f = fopen(spec + 1, "rb");
            size_t n;
            if (!f) {
                tas_log("cannot open script %s", spec + 1);
            } else {
                n = fread(buf, 1, sizeof buf - 1, f);
                fclose(f);
                buf[n] = 0;
                AcquireSRWLockExclusive(&tas_lock);
                tas_parse_script(buf);
                ReleaseSRWLockExclusive(&tas_lock);
            }
        } else {
            AcquireSRWLockExclusive(&tas_lock);
            tas_parse_script(spec);
            ReleaseSRWLockExclusive(&tas_lock);
        }
    }

    if (s_cmd_path[0] || s_status_path[0] || s_event_count || s_record_path[0]
        || s_seed_pending) {
        xbox_frame_flip_hook = tas_frame_flip;
        tas_log("harness active: script=%s cmds=%s status=%s record=%s seed=%u",
                s_script_spec[0] ? s_script_spec : "-",
                s_cmd_path[0] ? s_cmd_path : "-",
                s_status_path[0] ? s_status_path : "-",
                s_record_path[0] ? s_record_path : "-",
                s_seed_forced);
    }

    /* Installed even when idle: recording can be switched on live, and the
     * idle override is one branch per pad report. */
    usb_gamepad_override = tas_override;
}
