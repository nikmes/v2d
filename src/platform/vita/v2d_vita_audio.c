/*
 * v2d Vita audio device: 4 MiB audio block, mixer thread pinned to a second user
 * core, sceAudioOut MAIN port (512 frames, 48 kHz, stereo S16) and blocking output.
 */
#include "v2d_vita_internal.h"
#include "v2d_audio.h"
#include "raylib.h"

#include <string.h>

#include <psp2/audioout.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

static struct {
    SceUID block_uid;
    void *block;
    SceUID tid;
    SceUID dtid;
    volatile int port;
    volatile int state; /* 0 starting/stopped, 1 ready, -1 failed */
    volatile int quit;
    volatile uint32_t out_calls;
    volatile uint32_t out_late;
    volatile uint32_t out_max_gap_us;
    volatile int mix_prio;
    volatile int mix_mask;
    volatile int dec_prio;
    volatile int dec_mask;
    uint64_t out_last_us;
} a = { -1, NULL, -1, -1, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

/* Two grains: sceAudioOutOutput returns while the submitted grain is still being
 * played, so the mixer must render the next grain into the other buffer. */
static int16_t s_mix_buf[2][V2D_AUDIO_BUFFER_FRAMES * V2D_AUDIO_CHANNELS]
    __attribute__((aligned(64)));

static int decode_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    a.dec_prio = sceKernelGetThreadCurrentPriority();
    a.dec_mask = sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());
    while (!v2d__audio_stop_requested() && !a.quit) {
        v2d__audio_music_service();
        sceKernelDelayThread(v2d__audio_music_busy() ? 2000u : 10000u);
    }
    sceKernelExitThread(0);
    return 0;
}

static int audio_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    a.mix_prio = sceKernelGetThreadCurrentPriority();
    a.mix_mask = sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());

    int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, V2D_AUDIO_BUFFER_FRAMES,
                                   V2D_AUDIO_SAMPLE_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (port < 0) {
        a.port = port;
        a.state = -1;
        sceKernelExitThread(0);
        return 0;
    }
    a.port = port;
    a.state = 1;
    int buf_idx = 0;

    while (!v2d__audio_stop_requested() && !a.quit) {
        uint64_t t0 = (uint64_t)sceKernelGetProcessTimeWide();
        if (a.out_last_us != 0) {
            uint64_t gap = t0 - a.out_last_us;
            uint32_t gap_us = gap > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)gap;
            if (gap_us > a.out_max_gap_us) a.out_max_gap_us = gap_us;
            if (gap_us > 12000u) a.out_late++;
        }
        a.out_last_us = t0;
        a.out_calls++;
        int16_t *mix = s_mix_buf[buf_idx];
        buf_idx ^= 1;
        v2d__audio_process_commands();
        v2d__audio_render(mix, V2D_AUDIO_BUFFER_FRAMES);
        uint64_t t1 = (uint64_t)sceKernelGetProcessTimeWide();
        v2d__audio_record_mix((uint32_t)(t1 - t0));

        int e = sceAudioOutOutput(port, mix);
        if (e >= 0) continue;

        v2d__audio_record_output_error();
        sceAudioOutReleasePort(port);
        port = -1;
        a.port = -1;
        while (!v2d__audio_stop_requested() && !a.quit) {
            sceKernelDelayThread(250000);
            port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, V2D_AUDIO_BUFFER_FRAMES,
                                       V2D_AUDIO_SAMPLE_RATE, SCE_AUDIO_OUT_MODE_STEREO);
            if (port >= 0) {
                a.port = port;
                buf_idx = 0;
                v2d__audio_record_reopen();
                break;
            }
            v2d__audio_record_output_error();
        }
    }

    if (port >= 0) {
        sceAudioOutOutput(port, NULL); /* drain the last buffer */
        sceAudioOutReleasePort(port);
    }
    a.port = -1;
    a.state = 0;
    sceKernelExitThread(0);
    return 0;
}

static void platform_free_block(void *ctx)
{
    (void)ctx;
    if (a.block_uid >= 0) {
        sceKernelFreeMemBlock(a.block_uid);
        a.block_uid = -1;
    }
    a.block = NULL;
}

static void platform_stop_thread(void *ctx)
{
    (void)ctx;
    v2d__audio_request_shutdown();
    a.quit = 1;
    if (a.dtid >= 0) {
        sceKernelWaitThreadEnd(a.dtid, NULL, NULL);
        sceKernelDeleteThread(a.dtid);
        a.dtid = -1;
    }
    if (a.tid >= 0) {
        sceKernelWaitThreadEnd(a.tid, NULL, NULL);
        sceKernelDeleteThread(a.tid);
        a.tid = -1;
    }
    if (a.out_calls > 0) {
        TraceLog(LOG_INFO,
                 "AUDIO: output cadence calls=%u late(>12ms)=%u max_gap_us=%u; mixer prio=0x%X "
                 "mask=0x%05X; decode prio=0x%X mask=0x%05X",
                 (unsigned)a.out_calls, (unsigned)a.out_late, (unsigned)a.out_max_gap_us,
                 (unsigned)a.mix_prio, (unsigned)a.mix_mask, (unsigned)a.dec_prio,
                 (unsigned)a.dec_mask);
    }
    a.out_calls = a.out_late = a.out_max_gap_us = 0;
    a.out_last_us = 0;
    v2d__audio_set_thread_mode(0);
}

static int platform_start(void *ctx)
{
    (void)ctx;
    a.block_uid = sceKernelAllocMemBlock("v2d_audio_buf", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
                                         V2D_AUDIO_BLOCK_BYTES, NULL);
    if (a.block_uid < 0) {
        TraceLog(LOG_ERROR, "AUDIO: audio memory block alloc failed 0x%08X",
                 (unsigned)a.block_uid);
        return -1;
    }
    if (sceKernelGetMemBlockBase(a.block_uid, &a.block) < 0 || !a.block) {
        TraceLog(LOG_ERROR, "AUDIO: audio memory block base failed");
        platform_free_block(NULL);
        return -1;
    }
    if (v2d__audio_core_attach(a.block, V2D_AUDIO_BLOCK_BYTES) < 0) {
        platform_free_block(NULL);
        return -1;
    }

    a.state = 0;
    a.quit = 0;
    a.tid = sceKernelCreateThread("v2d_audio", audio_thread, 0x10000100, 0x10000, 0,
                                  SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (a.tid < 0) {
        TraceLog(LOG_ERROR, "AUDIO: mixer thread create failed 0x%08X", (unsigned)a.tid);
        v2d__audio_core_shutdown();
        platform_free_block(NULL);
        return -1;
    }
    int sr = sceKernelStartThread(a.tid, 0, NULL);
    int mask = sceKernelGetThreadCpuAffinityMask(a.tid);
    TraceLog(LOG_INFO,
             "AUDIO: mixer thread 0x%08X priority=0x%08X stack=%u KiB create_mask=0x%05X mask=0x%05X start=0x%08X",
             (unsigned)a.tid, 0x10000100u, 64u, (unsigned)SCE_KERNEL_CPU_MASK_USER_1,
             (unsigned)mask, (unsigned)sr);
    if (sr < 0) {
        TraceLog(LOG_ERROR, "AUDIO: mixer thread start failed 0x%08X", (unsigned)sr);
        sceKernelDeleteThread(a.tid);
        a.tid = -1;
        v2d__audio_core_shutdown();
        platform_free_block(NULL);
        return -1;
    }

    for (int i = 0; i < 2000 && a.state == 0; i++) sceKernelDelayThread(1000);
    if (a.state != 1) {
        TraceLog(LOG_ERROR, "AUDIO: mixer thread failed to open port (port ret=0x%08X state=%d)",
                 (unsigned)a.port, a.state);
        platform_stop_thread(NULL);
        v2d__audio_core_shutdown();
        platform_free_block(NULL);
        return -1;
    }
    v2d__audio_set_thread_mode(1);

    int len = sceAudioOutGetConfig(a.port, SCE_AUDIO_OUT_CONFIG_TYPE_LEN);
    int freq = sceAudioOutGetConfig(a.port, SCE_AUDIO_OUT_CONFIG_TYPE_FREQ);
    int mode = sceAudioOutGetConfig(a.port, SCE_AUDIO_OUT_CONFIG_TYPE_MODE);
    int adopt = sceAudioOutGetAdopt(SCE_AUDIO_OUT_PORT_TYPE_MAIN);
    TraceLog(LOG_INFO,
             "AUDIO: port=%d grain=%u rate=%u stereo s16; config len=%d freq=%d mode=%d adopt=%d; block=%u KiB",
             a.port, (unsigned)V2D_AUDIO_BUFFER_FRAMES, (unsigned)V2D_AUDIO_SAMPLE_RATE, len,
             freq, mode, adopt, (unsigned)(V2D_AUDIO_BLOCK_BYTES / 1024u));

    a.dtid = sceKernelCreateThread("v2d_decode", decode_thread, 0x10000100, 0x10000, 0,
                                   SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (a.dtid < 0) {
        TraceLog(LOG_ERROR, "AUDIO: decode thread create failed 0x%08X", (unsigned)a.dtid);
        platform_stop_thread(NULL);
        v2d__audio_core_shutdown();
        platform_free_block(NULL);
        return -1;
    }
    int dsr = sceKernelStartThread(a.dtid, 0, NULL);
    int dmask = sceKernelGetThreadCpuAffinityMask(a.dtid);
    TraceLog(LOG_INFO,
             "AUDIO: decode thread 0x%08X priority=0x%08X stack=%u KiB create_mask=0x%05X mask=0x%05X start=0x%08X",
             (unsigned)a.dtid, 0x10000100u, 64u, (unsigned)SCE_KERNEL_CPU_MASK_USER_2,
             (unsigned)dmask, (unsigned)dsr);
    if (dsr < 0) {
        TraceLog(LOG_ERROR, "AUDIO: decode thread start failed 0x%08X", (unsigned)dsr);
        sceKernelDeleteThread(a.dtid);
        a.dtid = -1;
        platform_stop_thread(NULL);
        v2d__audio_core_shutdown();
        platform_free_block(NULL);
        return -1;
    }
    return 0;
}

static void platform_sleep_ms(void *ctx, int ms)
{
    (void)ctx;
    if (ms <= 0) ms = 1;
    sceKernelDelayThread((SceUInt)ms * 1000u);
}

static const V2dAudioPlatformOps k_ops = {
    .ctx = NULL,
    .start = platform_start,
    .stop_thread = platform_stop_thread,
    .free_block = platform_free_block,
    .sleep_ms = platform_sleep_ms,
};

const V2dAudioPlatformOps *v2d__platform_audio_ops(void)
{
    return &k_ops;
}
