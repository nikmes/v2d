/*
 * v2d Vita input platform layer: SceCtrl (Ext2 with fallback) and SceTouch polling.
 * Raw samples are mapped to canonical V2D_PAD_* bits and committed to the portable core.
 */
#include "v2d_vita_internal.h"
#include "v2d_input.h"
#include "raylib.h"

#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/touch.h>

enum {
    PAD_API_EXT2 = 0,
    PAD_API_POS2 = 1,
    PAD_API_POS = 2,
    PAD_API_NONE = 3
};

static int s_pad_api = PAD_API_NONE;
static int s_pad_api_ret;
static int s_sampling_ret = -1;
static int s_port_type[V2D_INPUT_PORTS];
static int s_rear_started;
static int s_logged_poll_error;

static uint32_t map_sce_buttons(uint32_t b, int ext2)
{
    uint32_t p = 0;
    if (b & SCE_CTRL_SELECT) p |= V2D_PAD_SELECT;
    if (b & SCE_CTRL_START) p |= V2D_PAD_START;
    if (b & SCE_CTRL_UP) p |= V2D_PAD_UP;
    if (b & SCE_CTRL_RIGHT) p |= V2D_PAD_RIGHT;
    if (b & SCE_CTRL_DOWN) p |= V2D_PAD_DOWN;
    if (b & SCE_CTRL_LEFT) p |= V2D_PAD_LEFT;
    if (b & SCE_CTRL_TRIANGLE) p |= V2D_PAD_TRIANGLE;
    if (b & SCE_CTRL_CIRCLE) p |= V2D_PAD_CIRCLE;
    if (b & SCE_CTRL_CROSS) p |= V2D_PAD_CROSS;
    if (b & SCE_CTRL_SQUARE) p |= V2D_PAD_SQUARE;
    if (ext2) {
        /* Ext2: L1/R1 are the bumper bits (Vita physical L/R map here per ctrl.h);
         * LTRIGGER/RTRIGGER carry L2/R2 on paired controllers. */
        if (b & SCE_CTRL_L1) p |= V2D_PAD_L1;
        if (b & SCE_CTRL_R1) p |= V2D_PAD_R1;
        if (b & SCE_CTRL_LTRIGGER) p |= V2D_PAD_L2;
        if (b & SCE_CTRL_RTRIGGER) p |= V2D_PAD_R2;
        if (b & SCE_CTRL_L3) p |= V2D_PAD_L3;
        if (b & SCE_CTRL_R3) p |= V2D_PAD_R3;
    } else {
        /* Non-Ext2 (plain PeekBufferPositive/Positive2): Vita physical L/R are
         * reported on LTRIGGER/RTRIGGER; L1/R1/L3/R3 are unavailable. */
        if (b & SCE_CTRL_LTRIGGER) p |= V2D_PAD_L1;
        if (b & SCE_CTRL_RTRIGGER) p |= V2D_PAD_R1;
    }
    return p;
}

/* On fw 3.70 `sceCtrlPeekBufferPositiveExt2` returns centered analog axes on the
 * internal pad (buttons are fine); Positive2/Positive carry the real stick values.
 * Keep Ext2 for port 0 buttons and take only lx/ly/rx/ry from Positive2/Positive. */
static int peek_port0_axes(SceCtrlData *data)
{
    memset(data, 0, sizeof(*data));
    int r = sceCtrlPeekBufferPositive2(0, data, 1);
    if (r < 0) r = sceCtrlPeekBufferPositive(0, data, 1);
    return r;
}

static int peek_port(int port, SceCtrlData *data)
{
    memset(data, 0, sizeof(*data));
    if (port == 0) {
        switch (s_pad_api) {
        case PAD_API_EXT2:
            return sceCtrlPeekBufferPositiveExt2(0, data, 1);
        case PAD_API_POS2:
            return sceCtrlPeekBufferPositive2(0, data, 1);
        case PAD_API_POS:
            return sceCtrlPeekBufferPositive(0, data, 1);
        default:
            return -1;
        }
    }
    if (s_pad_api != PAD_API_EXT2 || s_port_type[port] == 0) return -1;
    return sceCtrlPeekBufferPositiveExt2(port, data, 1);
}

int v2d__vita_input_init(void)
{
    v2d__input_init();
    s_rear_started = 0;
    s_logged_poll_error = 0;

    /* sceCtrlSetSamplingMode returns the previous mode (>= 0) or a negative error;
     * read back the active mode and fall back to ANALOG if WIDE did not stick. */
    s_sampling_ret = sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    if (s_sampling_ret < 0) {
        TraceLog(LOG_WARNING, "INPUT: set sampling ANALOG_WIDE failed 0x%08X, trying ANALOG",
                 (unsigned)s_sampling_ret);
        s_sampling_ret = sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    }
    SceCtrlPadInputMode active_mode = SCE_CTRL_MODE_DIGITAL;
    int mode_ret = sceCtrlGetSamplingMode(&active_mode);
    if (mode_ret < 0 || active_mode != SCE_CTRL_MODE_ANALOG_WIDE) {
        int prev = sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
        SceCtrlPadInputMode mode2 = SCE_CTRL_MODE_DIGITAL;
        int mr2 = sceCtrlGetSamplingMode(&mode2);
        TraceLog(LOG_WARNING,
                 "INPUT: sampling mode WIDE not active (get=%d ret=0x%08X), set ANALOG prev=%d get=%d ret=0x%08X",
                 (int)active_mode, (unsigned)mode_ret, prev, (int)mode2, (unsigned)mr2);
        active_mode = mode2;
    }

    SceCtrlPortInfo pi;
    memset(&pi, 0, sizeof(pi));
    int pr = sceCtrlGetControllerPortInfo(&pi);
    for (int i = 0; i < V2D_INPUT_PORTS; i++) s_port_type[i] = 0;
    if (pr >= 0) {
        for (int i = 0; i < V2D_INPUT_PORTS; i++) s_port_type[i] = pi.port[i];
        TraceLog(LOG_INFO, "INPUT: ctrl ports=%u,%u,%u,%u,%u (types; 0=unpaired 1=phy 2=virt 4=ds3 8=ds4)",
                 pi.port[0], pi.port[1], pi.port[2], pi.port[3], pi.port[4]);
    } else {
        TraceLog(LOG_WARNING, "INPUT: sceCtrlGetControllerPortInfo failed 0x%08X", (unsigned)pr);
    }

    SceCtrlData d;
    s_pad_api_ret = sceCtrlPeekBufferPositiveExt2(0, &d, 1);
    if (s_pad_api_ret >= 0) {
        s_pad_api = PAD_API_EXT2;
    } else {
        s_pad_api_ret = sceCtrlPeekBufferPositive2(0, &d, 1);
        if (s_pad_api_ret >= 0) {
            s_pad_api = PAD_API_POS2;
        } else {
            s_pad_api_ret = sceCtrlPeekBufferPositive(0, &d, 1);
            s_pad_api = (s_pad_api_ret >= 0) ? PAD_API_POS : PAD_API_NONE;
        }
    }
    SceCtrlData ad;
    int axes_api = peek_port0_axes(&ad) >= 0 ? 1 : 0;
    TraceLog(LOG_INFO,
             "INPUT: sampling mode ret=0x%08X active=%d; pad api=%s ret=0x%08X; sticks ext2=%u,%u,%u,%u positive2=%u,%u,%u,%u (axes_api=%d)",
             (unsigned)s_sampling_ret, (int)active_mode,
             s_pad_api == PAD_API_EXT2 ? "Ext2" : (s_pad_api == PAD_API_POS2 ? "Positive2"
                                                 : (s_pad_api == PAD_API_POS ? "Positive" : "none")),
             (unsigned)s_pad_api_ret, d.lx, d.ly, d.rx, d.ry, ad.lx, ad.ly, ad.rx, ad.ry,
             axes_api);

    for (int port = 0; port < 2; port++) {
        SceTouchPanelInfo tp;
        memset(&tp, 0, sizeof(tp));
        int tr = sceTouchGetPanelInfo((SceUInt32)port, &tp);
        if (tr >= 0) {
            v2d__input_set_touch_panel(port, tp.minAaX, tp.maxAaX, tp.minAaY, tp.maxAaY);
            TraceLog(LOG_INFO, "INPUT: touch %s panel aa=(%d..%d,%d..%d) disp=(%d..%d,%d..%d) force=(%u..%u)",
                     port == 0 ? "front" : "rear", tp.minAaX, tp.maxAaX, tp.minAaY, tp.maxAaY,
                     tp.minDispX, tp.maxDispX, tp.minDispY, tp.maxDispY, tp.minForce, tp.maxForce);
        } else {
            TraceLog(LOG_WARNING, "INPUT: sceTouchGetPanelInfo(%d) failed 0x%08X", port, (unsigned)tr);
        }
    }

    int fr = sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    int br = sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_STOP);
    TraceLog(LOG_INFO, "INPUT: touch sampling front START ret=0x%08X, rear STOP ret=0x%08X",
             (unsigned)fr, (unsigned)br);
    /* Take an initial snapshot so queries work before the first BeginDrawing. */
    v2d__vita_input_poll();
    return 0;
}

void v2d__vita_input_shutdown(void)
{
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_STOP);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_STOP);
    TraceLog(LOG_INFO, "INPUT: shutdown");
}

void v2d__vita_input_poll(void)
{
    V2dInputRaw raw;
    memset(&raw, 0, sizeof(raw));
    raw.timestamp_us = (uint64_t)sceKernelGetProcessTimeWide();

    for (int port = 0; port < V2D_INPUT_PORTS; port++) {
        SceCtrlData d;
        int r = peek_port(port, &d);
        if (r < 0) {
            if (port == 0 && !s_logged_poll_error) {
                s_logged_poll_error = 1;
                TraceLog(LOG_WARNING, "INPUT: pad poll failed 0x%08X", (unsigned)r);
            }
            continue;
        }
        V2dInputPortRaw *rp = &raw.port[port];
        rp->ready = 1;
        rp->pad = map_sce_buttons(d.buttons, (port == 0) ? (s_pad_api == PAD_API_EXT2) : 1);
        rp->lx = d.lx;
        rp->ly = d.ly;
        rp->rx = d.rx;
        rp->ry = d.ry;
        if (port == 0) {
            SceCtrlData a;
            if (peek_port0_axes(&a) >= 0) {
                rp->lx = a.lx;
                rp->ly = a.ly;
                rp->rx = a.rx;
                rp->ry = a.ry;
            }
        }
        rp->lt = d.lt;
        rp->rt = d.rt;
    }

    int tc = 0;
    SceTouchData td;
    memset(&td, 0, sizeof(td));
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1) >= 0) {
        for (unsigned int i = 0; i < td.reportNum && i < SCE_TOUCH_MAX_REPORT && tc < V2D_INPUT_RAW_TOUCH;
             i++) {
            raw.touch[tc].panel = 0;
            raw.touch[tc].id = td.report[i].id;
            raw.touch[tc].x = td.report[i].x;
            raw.touch[tc].y = td.report[i].y;
            tc++;
        }
    }

    int rear = v2d__input_rear_enabled();
    if (rear != s_rear_started) {
        int r = sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK,
                                         rear ? SCE_TOUCH_SAMPLING_STATE_START
                                              : SCE_TOUCH_SAMPLING_STATE_STOP);
        TraceLog(LOG_INFO, "INPUT: rear touch %s ret=0x%08X", rear ? "on" : "off", (unsigned)r);
        s_rear_started = rear;
    }
    if (rear) {
        SceTouchData bd;
        memset(&bd, 0, sizeof(bd));
        if (sceTouchPeek(SCE_TOUCH_PORT_BACK, &bd, 1) >= 0) {
            for (unsigned int i = 0; i < bd.reportNum && i < SCE_TOUCH_MAX_REPORT &&
                                    tc < V2D_INPUT_RAW_TOUCH;
                 i++) {
                raw.touch[tc].panel = 1;
                raw.touch[tc].id = bd.report[i].id;
                raw.touch[tc].x = bd.report[i].x;
                raw.touch[tc].y = bd.report[i].y;
                tc++;
            }
        }
    }
    raw.touch_count = tc;
    v2d__input_update(&raw);
}

void PollInputEvents(void)
{
    v2d__vita_input_poll();
}

void v2d__platform_set_vibration(int port, int small, int large)
{
    SceCtrlActuator act;
    memset(&act, 0, sizeof(act));
    if (small < 0) small = 0;
    if (small > 255) small = 255;
    if (large < 0) large = 0;
    if (large > 255) large = 255;
    act.small = (unsigned char)small;
    act.large = (unsigned char)large;
    int r = sceCtrlSetActuator(port, &act);
    if (r < 0) {
        static int logged;
        if (!logged) {
            logged = 1;
            TraceLog(LOG_DEBUG, "INPUT: sceCtrlSetActuator(%d) failed 0x%08X", port, (unsigned)r);
        }
    }
}
