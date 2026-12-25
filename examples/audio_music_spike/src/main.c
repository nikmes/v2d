/* S09-T0 hardware probe: decode thread pinned to USER_2 decodes fixtures through the
 * real decoder interface while the mixer thread runs on USER_1 and the main loop
 * renders at 60 fps (three threads). Logs decode us per 1024 frames, RTF and checksums. */
#include <raylib.h>
#include <v2d.h>
#include "v2d_decoder.h"
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include <string.h>

typedef struct Fixture {
    const char *name;
    const char *ext;
    const char *path;
    uint32_t expect;
} Fixture;

static const Fixture s_fixtures[] = {
    { "tone48k_s16_mono.wav", ".wav", "app0:assets/tone48k_s16_mono.wav", 0x8C07D125u },
    { "tone48k_s16_mono.ogg", ".ogg", "app0:assets/tone48k_s16_mono.ogg", 0xC2867A75u },
    { "tone48k_s16_mono.mp3", ".mp3", "app0:assets/tone48k_s16_mono.mp3", 0x2BD0E548u },
    { "tone48k_s16_mono.qoa", ".qoa", "app0:assets/tone48k_s16_mono.qoa", 0x2716B2CAu },
};
#define NFIX (int)(sizeof(s_fixtures) / sizeof(s_fixtures[0]))

static unsigned char *s_data[NFIX];
static int s_size[NFIX];
static int16_t s_ring[65536 / 2]; /* 64 KiB decode ring model */
static volatile int s_done;
static int s_errors;
static SceUID s_spike_tid = -1;
static volatile int s_probe_go;

static int probe_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    SceUID self = sceKernelGetThreadId();
    TraceLog(LOG_INFO, "audio_music_spike: affprobe running self=0x%08X self_mask=0x%05X",
             (unsigned)self, (unsigned)sceKernelGetThreadCpuAffinityMask(self));
    while (!s_probe_go) sceKernelDelayThread(20000);
    return 0;
}

static void probe_affinity(int create_mask)
{
    SceUID pt = sceKernelCreateThread("v2d_affprobe", probe_thread, 0x10000100, 0x4000, 0,
                                      create_mask, NULL);
    if (pt < 0) {
        TraceLog(LOG_WARNING, "audio_music_spike: affprobe create failed 0x%08X", (unsigned)pt);
        return;
    }
    s_probe_go = 0;
    int cr = (create_mask == 0)
                 ? sceKernelChangeThreadCpuAffinityMask(pt, SCE_KERNEL_CPU_MASK_USER_2)
                 : 0;
    int m_before = sceKernelGetThreadCpuAffinityMask(pt);
    int sr = sceKernelStartThread(pt, 0, NULL);
    int m_after = sceKernelGetThreadCpuAffinityMask(pt);
    sceKernelDelayThread(150000);
    int m_running = sceKernelGetThreadCpuAffinityMask(pt);
    int c2 = sceKernelChangeThreadCpuAffinityMask(pt, SCE_KERNEL_CPU_MASK_USER_1);
    int m_changed = sceKernelGetThreadCpuAffinityMask(pt);
    s_probe_go = 1;
    int wr = sceKernelWaitThreadEnd(pt, NULL, NULL);
    int m_ended = sceKernelGetThreadCpuAffinityMask(pt);
    sceKernelDeleteThread(pt);
    TraceLog(LOG_INFO,
             "audio_music_spike: affprobe create_mask=0x%05X change_ret=0x%08X before=0x%05X start=0x%08X after=0x%05X running=0x%05X change2=0x%08X changed=0x%05X wait=0x%08X ended=0x%05X",
             (unsigned)create_mask, (unsigned)cr, (unsigned)m_before, (unsigned)sr,
             (unsigned)m_after, (unsigned)m_running, (unsigned)c2, (unsigned)m_changed,
             (unsigned)wr, (unsigned)m_ended);
}

static uint32_t fnv1a(const int16_t *pcm, int samples, uint32_t h)
{
    const uint8_t *b = (const uint8_t *)pcm;
    for (int i = 0; i < samples * 2; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

static void decode_one(int idx)
{
    const Fixture *f = &s_fixtures[idx];
    V2dDecoder dec;
    if (v2d__decoder_open(&dec, f->ext, s_data[idx], s_size[idx]) != 0) {
        TraceLog(LOG_ERROR, "audio_music_spike: open failed %s", f->name);
        s_errors++;
        return;
    }
    uint32_t actual = 0;
    int serr = v2d__decoder_seek(&dec, dec.total_frames / 2u, &actual);
    int16_t probe[256 * 2];
    int got = serr == 0 ? v2d__decoder_read(&dec, probe, 256) : 0;
    int rerr = v2d__decoder_seek(&dec, 0, &actual);
    TraceLog(LOG_INFO, "audio_music_spike: %s open rate=%u ch=%u frames=%u seek_half=%d actual=%u probe=%d rewind=%d",
             f->name, dec.rate, dec.channels, dec.total_frames, serr, actual, got, rerr);

    uint64_t audio_us = (uint64_t)dec.total_frames * 1000000ULL / dec.rate;
    int passes = (int)(1000000ULL / (audio_us ? audio_us : 1)) + 1;
    if (passes < 2) passes = 2;
    uint64_t total_us = 0, max_us = 0;
    uint64_t chunks = 0;
    uint32_t hash = 2166136261u;
    uint32_t hash_first = 0;
    int16_t pcm[1024 * 2];
    int ring_pos = 0;
    for (int p = 0; p < passes; p++) {
        for (;;) {
            uint64_t t0 = sceKernelGetProcessTimeWide();
            int n = v2d__decoder_read(&dec, pcm, 1024);
            uint64_t t1 = sceKernelGetProcessTimeWide();
            if (n <= 0) break;
            uint64_t us = t1 - t0;
            total_us += us;
            if (us > max_us) max_us = us;
            chunks++;
            int bytes = n * (int)dec.channels * 2;
            int off = ring_pos & 65535;
            int first = 65536 - off;
            if (first > bytes) first = bytes;
            memcpy((unsigned char *)s_ring + off, pcm, (size_t)first);
            if (bytes > first) memcpy(s_ring, (unsigned char *)pcm + first, (size_t)(bytes - first));
            ring_pos = (ring_pos + bytes) & 65535;
            if (p == 0) hash = fnv1a(pcm, n * (int)dec.channels, hash);
            if (n < 1024) break;
        }
        if (p == 0) hash_first = hash;
        uint32_t act = 0;
        v2d__decoder_seek(&dec, 0, &act);
    }
    double rtf = audio_us > 0 ? (double)total_us / (double)(audio_us * (uint64_t)passes) : 0.0;
    TraceLog(LOG_INFO,
             "audio_music_spike: %s passes=%d chunks=%llu chunk_us avg/max=%u/%u rtf=%.4f checksum=0x%08X expect=0x%08X match=%d ring=%d",
             f->name, passes, (unsigned long long)chunks,
             chunks ? (unsigned)(total_us / chunks) : 0u, (unsigned)max_us, rtf, hash_first,
             f->expect, hash_first == f->expect, ring_pos);
    if (hash_first != f->expect) s_errors++;
    v2d__decoder_close(&dec);
}

static int decode_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    TraceLog(LOG_INFO, "audio_music_spike: decode thread running self=0x%08X self_mask=0x%05X main_read_mask=0x%05X",
             (unsigned)sceKernelGetThreadId(),
             (unsigned)sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId()),
             (unsigned)sceKernelGetThreadCpuAffinityMask(s_spike_tid));
    for (int i = 0; i < NFIX; i++) decode_one(i);
    uint64_t t1 = sceKernelGetProcessTimeWide();
    TraceLog(LOG_INFO, "audio_music_spike: decode thread done us=%llu errors=%d",
             (unsigned long long)(t1 - t0), s_errors);
    s_done = 1;
    return 0;
}

int main(void)
{
    InitWindow(960, 544, "v2d audio music spike");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    for (int i = 0; i < NFIX; i++) {
        s_data[i] = LoadFileData(s_fixtures[i].path, &s_size[i]);
        if (!s_data[i] || s_size[i] <= 0) {
            TraceLog(LOG_ERROR, "audio_music_spike: load failed %s", s_fixtures[i].path);
            s_errors++;
            s_size[i] = 0;
        }
    }

    probe_affinity(0);
    probe_affinity(SCE_KERNEL_CPU_MASK_USER_2);
    InitAudioDevice();
    TraceLog(LOG_INFO, "audio_music_spike: InitAudioDevice ready=%d", IsAudioDeviceReady());
    Music loop = LoadMusicStream("app0:assets/tone48k_s16_mono.ogg");
    TraceLog(LOG_INFO, "audio_music_spike: loop music valid=%d frames=%u rate=%u ch=%u length=%.3f",
             IsMusicValid(loop), loop.frameCount, loop.stream.sampleRate, loop.stream.channels,
             GetMusicTimeLength(loop));
    if (IsMusicValid(loop)) PlayMusicStream(loop);

    SceUID tid = sceKernelCreateThread("v2d_decspike", decode_thread, 0x10000100, 0x10000, 0,
                                      SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (tid < 0) {
        TraceLog(LOG_ERROR, "audio_music_spike: thread create failed 0x%08X", (unsigned)tid);
        s_errors++;
    } else {
        s_spike_tid = tid;
        int sr = sceKernelStartThread(tid, 0, NULL);
        int mask = sceKernelGetThreadCpuAffinityMask(tid);
        TraceLog(LOG_INFO,
                 "audio_music_spike: decode thread 0x%08X priority=0x%08X stack=64 KiB create_mask=0x%05X mask_after=0x%05X start=0x%08X",
                 (unsigned)tid, 0x10000100u, (unsigned)SCE_KERNEL_CPU_MASK_USER_2,
                 (unsigned)mask, (unsigned)sr);
    }

    const Color bg = { 18, 20, 30, 255 };
    for (int frame = 0; frame < 300 && !WindowShouldClose(); frame++) {
        if (IsMusicValid(loop)) UpdateMusicStream(loop);
        if (frame % 60 == 0) {
            V2dAudioStats st;
            v2d_audio_stats(&st);
            TraceLog(LOG_INFO,
                     "audio_music_spike: frame=%d fps=%d decode_done=%d voices=%u mix_us avg/max=%u/%u xruns=%u music_under=%u mem=%u/%u",
                     frame, GetFPS(), s_done, st.voices_active, st.mix_us_avg, st.mix_us_max,
                     st.xruns, st.music_underruns, st.mem_used, st.mem_peak);
        }
        BeginDrawing();
        ClearBackground(bg);
        DrawText("v2d audio music spike", 20, 16, 24, RAYWHITE);
        DrawText(TextFormat("decode done=%d  fps=%d  errors=%d", s_done, GetFPS(), s_errors),
                 20, 56, 20, GRAY);
        DrawText("decode thread USER_2 0x40000; mixer USER_1 0x20000; main loop 60 fps",
                 20, 96, 18, DARKGRAY);
        EndDrawing();
    }

    if (tid >= 0) {
        int wr = sceKernelWaitThreadEnd(tid, NULL, NULL);
        sceKernelDeleteThread(tid);
        TraceLog(LOG_INFO, "audio_music_spike: thread joined wait=0x%08X done=%d errors=%d",
                 (unsigned)wr, s_done, s_errors);
    }
    if (IsMusicValid(loop)) UnloadMusicStream(loop);
    V2dAudioStats st;
    v2d_audio_stats(&st);
    TraceLog(LOG_INFO,
             "audio_music_spike: final voices=%u buffers=%u mix_us avg/max=%u/%u xruns=%u errors=%u music_live=%u underruns=%u decode_errors=%u mem=%u/%u music_mem=%u/%u",
             st.voices_active, st.buffers, st.mix_us_avg, st.mix_us_max, st.xruns,
             st.output_errors, st.music_live, st.music_underruns, st.decode_errors, st.mem_used,
             st.mem_peak, st.music_mem_used, st.music_mem_peak);
    CloseAudioDevice();
    for (int i = 0; i < NFIX; i++) {
        if (s_data[i]) UnloadFileData(s_data[i]);
    }
    v2d_request_close();
    CloseWindow();
    return 0;
}
