/* S08-T0 hardware audio probe: port open/config, blocking cadence, drain/release,
 * grain 512 vs 1024, thread affinity readback, audible 440 Hz tone. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/audioout.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <math.h>

#define SR 48000
static int16_t s_buf[1024 * 2];
static double s_phase;

static void fill_tone(int frames)
{
    const double inc = 2.0 * 3.141592653589793 * 440.0 / (double)SR;
    for (int i = 0; i < frames; i++) {
        int16_t v = (int16_t)(12000.0 * sin(s_phase));
        s_phase += inc;
        if (s_phase > 2.0 * 3.141592653589793) s_phase -= 2.0 * 3.141592653589793;
        s_buf[i * 2] = v;
        s_buf[i * 2 + 1] = v;
    }
}

static void probe_grain(int grain)
{
    int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, grain, SR, SCE_AUDIO_OUT_MODE_STEREO);
    TraceLog(LOG_INFO, "audio_spike: open grain=%d ret=0x%08X", grain, (unsigned)port);
    if (port < 0) return;
    int len = sceAudioOutGetConfig(port, SCE_AUDIO_OUT_CONFIG_TYPE_LEN);
    int freq = sceAudioOutGetConfig(port, SCE_AUDIO_OUT_CONFIG_TYPE_FREQ);
    int mode = sceAudioOutGetConfig(port, SCE_AUDIO_OUT_CONFIG_TYPE_MODE);
    int adopt = sceAudioOutGetAdopt(SCE_AUDIO_OUT_PORT_TYPE_MAIN);
    uint64_t t0 = (uint64_t)sceKernelGetProcessTimeWide();
    int blocks = (SR + grain - 1) / grain; /* ~1 s of tone */
    uint64_t min_us = UINT64_MAX, max_us = 0, sum_us = 0;
    for (int i = 0; i < blocks; i++) {
        fill_tone(grain);
        uint64_t b0 = (uint64_t)sceKernelGetProcessTimeWide();
        int e = sceAudioOutOutput(port, s_buf);
        uint64_t b1 = (uint64_t)sceKernelGetProcessTimeWide();
        if (e < 0) {
            TraceLog(LOG_WARNING, "audio_spike: output failed 0x%08X at block %d", (unsigned)e, i);
            break;
        }
        uint64_t us = b1 - b0;
        sum_us += us;
        if (us < min_us) min_us = us;
        if (us > max_us) max_us = us;
    }
    int rest_before = sceAudioOutGetRestSample(port);
    int er = sceAudioOutOutput(port, NULL);
    int rest_after = sceAudioOutGetRestSample(port);
    uint64_t t1 = (uint64_t)sceKernelGetProcessTimeWide();
    int rr = sceAudioOutReleasePort(port);
    TraceLog(LOG_INFO,
             "audio_spike: grain=%d config len=%d freq=%d mode=%d adopt=%d; %d blocks avg=%.2f ms min=%.2f ms max=%.2f ms total=%.2f ms; rest before=%d after=%d drain ret=0x%08X release ret=0x%08X",
             grain, len, freq, mode, adopt, blocks,
             (double)sum_us / (double)blocks / 1000.0, (double)min_us / 1000.0,
             (double)max_us / 1000.0, (double)(t1 - t0) / 1000.0, rest_before, rest_after,
             (unsigned)er, (unsigned)rr);
}

static int probe_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    TraceLog(LOG_INFO, "audio_spike: probe thread ran");
    return 0;
}

int main(void)
{
    InitWindow(960, 544, "v2d audio spike");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    TraceLog(LOG_INFO, "audio_spike: starting tone test (about 2 s audible)");
    probe_grain(512);
    probe_grain(1024);

    SceUID tid = sceKernelCreateThread("v2d_probe", probe_thread, 0x10000100, 0x10000, 0, 0, NULL);
    if (tid >= 0) {
        int cr = sceKernelChangeThreadCpuAffinityMask(tid, SCE_KERNEL_CPU_MASK_USER_1);
        int mask = sceKernelGetThreadCpuAffinityMask(tid);
        int sr = sceKernelStartThread(tid, 0, NULL);
        int wr = sceKernelWaitThreadEnd(tid, NULL, NULL);
        sceKernelDeleteThread(tid);
        TraceLog(LOG_INFO, "audio_spike: probe thread tid=0x%08X affinity ret=0x%08X mask=0x%05X start=0x%08X wait=0x%08X",
                 (unsigned)tid, (unsigned)cr, (unsigned)mask, (unsigned)sr, (unsigned)wr);
    } else {
        TraceLog(LOG_WARNING, "audio_spike: thread create failed 0x%08X", (unsigned)tid);
    }
    TraceLog(LOG_INFO, "audio_spike: tone test done");

    const Color bg = { 18, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);
        DrawText("audio_spike: tone test done (see log)", 20, 20, 22, RAYWHITE);
        EndDrawing();
    }
    v2d_request_close();
    CloseWindow();
    return 0;
}
