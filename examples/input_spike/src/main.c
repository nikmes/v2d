/* S07-T0 hardware input probe: logs Ext2 vs plain Pad bits, sticks, panel info and raw touch. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <string.h>

static int s_last_ext = -1, s_last_pos = -1;
static int s_last_tc = -1;
static int s_last_tid[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static int s_last_tx[8], s_last_ty[8];

int main(void)
{
    InitWindow(960, 544, "v2d input spike");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    SceCtrlPortInfo pi;
    memset(&pi, 0, sizeof(pi));
    int pr = sceCtrlGetControllerPortInfo(&pi);
    TraceLog(LOG_INFO, "input_spike: port_info ret=0x%08X ports=%u,%u,%u,%u,%u",
             (unsigned)pr, pi.port[0], pi.port[1], pi.port[2], pi.port[3], pi.port[4]);
    TraceLog(LOG_INFO, "input_spike: press buttons / move sticks / touch the screen (15 s)");

    const Color bg = { 20, 20, 30, 255 };
    unsigned last_ext = 0, last_pos = 0;
    int last_lx = -1, last_ly = -1, last_rx = -1, last_ry = -1;
    int last_lt = -1, last_rt = -1;
    for (int frame = 0; frame < 900 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);

        SceCtrlData e, p;
        memset(&e, 0, sizeof(e));
        memset(&p, 0, sizeof(p));
        int re = sceCtrlPeekBufferPositiveExt2(0, &e, 1);
        int rp = sceCtrlPeekBufferPositive(0, &p, 1);
        if (re != s_last_ext || rp != s_last_pos || (int)e.buttons != (int)last_ext ||
            (int)p.buttons != (int)last_pos || e.lx != last_lx || e.ly != last_ly ||
            e.rx != last_rx || e.ry != last_ry || e.lt != last_lt || e.rt != last_rt) {
            s_last_ext = re;
            s_last_pos = rp;
            last_ext = e.buttons;
            last_pos = p.buttons;
            last_lx = e.lx;
            last_ly = e.ly;
            last_rx = e.rx;
            last_ry = e.ry;
            last_lt = e.lt;
            last_rt = e.rt;
            TraceLog(LOG_INFO, "input_spike: ext2(ret=%d)=0x%08X plain(ret=%d)=0x%08X sticks lx=%u ly=%u rx=%u ry=%u lt=%u rt=%u",
                     re, e.buttons, rp, p.buttons, e.lx, e.ly, e.rx, e.ry, e.lt, e.rt);
        }

        SceTouchData td;
        memset(&td, 0, sizeof(td));
        int tr = sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1);
        int changed = (tr < 0) || (int)td.reportNum != s_last_tc;
        for (unsigned i = 0; i < td.reportNum && i < 8; i++) {
            if (td.report[i].id != s_last_tid[i] || td.report[i].x != s_last_tx[i] ||
                td.report[i].y != s_last_ty[i]) changed = 1;
        }
        if (changed) {
            s_last_tc = (tr < 0) ? -1 : (int)td.reportNum;
            TraceLog(LOG_INFO, "input_spike: touch ret=%d reportNum=%u libCount=%d",
                     tr, td.reportNum, GetTouchPointCount());
            for (unsigned i = 0; i < td.reportNum && i < 8; i++) {
                s_last_tid[i] = td.report[i].id;
                s_last_tx[i] = td.report[i].x;
                s_last_ty[i] = td.report[i].y;
                Vector2 lp = GetTouchPosition((int)i);
                TraceLog(LOG_INFO, "input_spike: touch[%u] id=%u force=%u raw=(%d,%d) lib=(%.0f,%.0f) preview=(%d,%d)",
                         i, td.report[i].id, td.report[i].force, td.report[i].x, td.report[i].y,
                         lp.x, lp.y, td.report[i].x * 960 / 1920, td.report[i].y * 544 / 1088);
            }
        }

        DrawText("input_spike: press buttons / move sticks / touch", 20, 20, 20, RAYWHITE);
        DrawText(TextFormat("ext2=0x%08X plain=0x%08X", last_ext, last_pos), 20, 60, 20, SKYBLUE);
        DrawText(TextFormat("sticks %d,%d  %d,%d  lt=%d rt=%d", last_lx, last_ly, last_rx, last_ry,
                            last_lt, last_rt), 20, 90, 20, GRAY);
        DrawText(TextFormat("touch count=%d", GetTouchPointCount()), 20, 120, 20, GRAY);
        EndDrawing();
    }

    v2d_request_close();
    CloseWindow();
    return 0;
}
