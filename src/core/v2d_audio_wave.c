#include "raylib.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dr_wav.h"

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern bool SaveFileData(const char *fileName, const void *data, int dataSize)
    __attribute__((weak));
extern bool SaveFileText(const char *fileName, const char *text) __attribute__((weak));
extern const char *GetFileNameWithoutExt(const char *filePath) __attribute__((weak));

static void wave_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static int wave_layout_ok(const Wave *w)
{
    if (!w || !w->data || w->frameCount == 0 || w->sampleRate == 0) return 0;
    if (w->channels < 1 || w->channels > 2) return 0;
    if (w->sampleSize != 8 && w->sampleSize != 16 && w->sampleSize != 32) return 0;
    return 1;
}

static size_t wave_frame_bytes(const Wave *w)
{
    return (size_t)w->channels * (size_t)(w->sampleSize / 8u);
}

static float wave_read_sample(const Wave *w, uint64_t frame, unsigned ch)
{
    const unsigned channels = w->channels;
    if (ch >= channels) ch = 0;
    uint64_t idx = frame * channels + ch;
    if (w->sampleSize == 8) {
        const unsigned char *p = (const unsigned char *)w->data;
        return ((float)p[idx] - 128.0f) / 128.0f;
    }
    if (w->sampleSize == 16) {
        const short *p = (const short *)w->data;
        return (float)p[idx] / 32768.0f;
    }
    const float *p = (const float *)w->data;
    return p[idx];
}

static void wave_store_sample(void *data, unsigned sampleSize, uint64_t idx, float v)
{
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    if (sampleSize == 8) {
        ((unsigned char *)data)[idx] = (unsigned char)(v * 127.0f + 128.0f);
    } else if (sampleSize == 16) {
        ((short *)data)[idx] = (short)(v * 32767.0f);
    } else {
        ((float *)data)[idx] = v;
    }
}

Wave WaveCopy(Wave wave)
{
    Wave copy;
    memset(&copy, 0, sizeof(copy));
    if (!wave_layout_ok(&wave)) return copy;
    size_t bytes = (size_t)wave.frameCount * wave_frame_bytes(&wave);
    copy.data = calloc(bytes ? bytes : 1, 1);
    if (!copy.data) return copy;
    memcpy(copy.data, wave.data, bytes);
    copy.frameCount = wave.frameCount;
    copy.sampleRate = wave.sampleRate;
    copy.sampleSize = wave.sampleSize;
    copy.channels = wave.channels;
    return copy;
}

void WaveCrop(Wave *wave, int initFrame, int finalFrame)
{
    if (!wave || !wave_layout_ok(wave)) {
        wave_log(LOG_WARNING, "WAVE: WaveCrop: invalid wave");
        return;
    }
    if (initFrame < 0 || initFrame >= finalFrame ||
        (unsigned int)finalFrame > wave->frameCount) {
        wave_log(LOG_WARNING, "WAVE: Crop range out of bounds");
        return;
    }
    int frames = finalFrame - initFrame;
    size_t fb = wave_frame_bytes(wave);
    void *data = calloc((size_t)frames * fb, 1);
    if (!data) return;
    memcpy(data, (unsigned char *)wave->data + (size_t)initFrame * fb, (size_t)frames * fb);
    free(wave->data);
    wave->data = data;
    wave->frameCount = (unsigned int)frames;
}

void WaveFormat(Wave *wave, int sampleRate, int sampleSize, int channels)
{
    if (!wave || !wave_layout_ok(wave) || sampleRate <= 0) {
        wave_log(LOG_WARNING, "WAVE: WaveFormat: invalid arguments");
        return;
    }
    if (sampleSize != 8 && sampleSize != 16 && sampleSize != 32) {
        wave_log(LOG_WARNING, "WAVE: WaveFormat: unsupported sample size %d", sampleSize);
        return;
    }
    unsigned int outCh = (channels == 1) ? 1u : 2u;
    unsigned int outBytes = (unsigned int)(sampleSize / 8);
    uint64_t outFrames = ((uint64_t)wave->frameCount * (uint64_t)sampleRate +
                          (uint64_t)wave->sampleRate - 1u) /
                         (uint64_t)wave->sampleRate;
    if (outFrames == 0u) return;
    if (outFrames > 0xFFFFFFFFull) {
        wave_log(LOG_WARNING, "WAVE: WaveFormat: output too large");
        return;
    }
    size_t outSize = (size_t)outFrames * outCh * outBytes;
    void *data = calloc(outSize ? outSize : 1, 1);
    if (!data) return;
    for (uint64_t i = 0; i < outFrames; i++) {
        double pos = (double)i * (double)wave->sampleRate / (double)sampleRate;
        uint64_t i0 = (uint64_t)pos;
        if (i0 >= wave->frameCount) i0 = wave->frameCount - 1u;
        uint64_t i1 = (i0 + 1u < wave->frameCount) ? i0 + 1u : i0;
        float frac = (float)(pos - (double)i0);
        for (unsigned int c = 0; c < outCh; c++) {
            unsigned int sc = (c < wave->channels) ? c : 0u;
            float v0 = wave_read_sample(wave, i0, sc);
            float v1 = wave_read_sample(wave, i1, sc);
            float v = v0 + (v1 - v0) * frac;
            wave_store_sample(data, (unsigned)sampleSize, i * outCh + c, v);
        }
    }
    free(wave->data);
    wave->data = data;
    wave->frameCount = (unsigned int)outFrames;
    wave->sampleSize = (unsigned int)sampleSize;
    wave->sampleRate = (unsigned int)sampleRate;
    wave->channels = outCh;
}

float *LoadWaveSamples(Wave wave)
{
    if (!wave_layout_ok(&wave)) return NULL;
    size_t total = (size_t)wave.frameCount * (size_t)wave.channels;
    float *samples = (float *)calloc(total, sizeof(float));
    if (!samples) return NULL;
    for (size_t i = 0; i < total; i++) {
        if (wave.sampleSize == 8) {
            samples[i] = (float)(((unsigned char *)wave.data)[i] - 128) / 128.0f;
        } else if (wave.sampleSize == 16) {
            samples[i] = (float)(((short *)wave.data)[i]) / 32768.0f;
        } else {
            samples[i] = ((float *)wave.data)[i];
        }
    }
    return samples;
}

void UnloadWaveSamples(float *samples)
{
    free(samples);
}

static int wave_ext_is(const char *fileName, const char *ext)
{
    if (!fileName || !ext) return 0;
    const char *dot = strrchr(fileName, '.');
    if (!dot) return 0;
    char a[8];
    size_t n = strlen(dot);
    if (n >= sizeof(a) || n != strlen(ext)) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = dot[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        a[i] = c;
    }
    a[n] = '\0';
    return strcmp(a, ext) == 0;
}

bool ExportWave(Wave wave, const char *fileName)
{
    bool result = false;
    if (!wave_layout_ok(&wave) || !fileName || !SaveFileData) return false;
    if (wave_ext_is(fileName, ".wav")) {
        drwav wav;
        memset(&wav, 0, sizeof(wav));
        drwav_data_format format;
        memset(&format, 0, sizeof(format));
        format.container = drwav_container_riff;
        format.format = (wave.sampleSize == 32) ? DR_WAVE_FORMAT_IEEE_FLOAT : DR_WAVE_FORMAT_PCM;
        format.channels = wave.channels;
        format.sampleRate = wave.sampleRate;
        format.bitsPerSample = wave.sampleSize;
        void *fileData = NULL;
        size_t fileDataSize = 0;
        if (drwav_init_memory_write(&wav, &fileData, &fileDataSize, &format, NULL)) {
            drwav_write_pcm_frames(&wav, wave.frameCount, wave.data);
            drwav_uninit(&wav);
            result = SaveFileData(fileName, fileData, (int)fileDataSize);
            drwav_free(fileData, NULL);
        }
    } else if (wave_ext_is(fileName, ".raw")) {
        int bytes = (int)((size_t)wave.frameCount * wave_frame_bytes(&wave));
        result = SaveFileData(fileName, wave.data, bytes);
    }
    if (result) wave_log(LOG_INFO, "FILEIO: [%s] Wave data exported successfully", fileName);
    else wave_log(LOG_WARNING, "FILEIO: [%s] Failed to export wave data", fileName);
    return result;
}

bool ExportWaveAsCode(Wave wave, const char *fileName)
{
    if (!wave_layout_ok(&wave) || !fileName || !SaveFileText) return false;
    int waveDataSize = (int)((size_t)wave.frameCount * wave_frame_bytes(&wave));
    char varFileName[256];
    const char *base = GetFileNameWithoutExt ? GetFileNameWithoutExt(fileName) : fileName;
    if (!base) base = "WAVE";
    snprintf(varFileName, sizeof(varFileName), "%s", base);
    for (int i = 0; varFileName[i]; i++) {
        if (varFileName[i] == '/' || varFileName[i] == '\\') {
            memmove(varFileName, varFileName + i + 1, strlen(varFileName + i + 1) + 1);
            i = -1;
            continue;
        }
        if (varFileName[i] >= 'a' && varFileName[i] <= 'z')
            varFileName[i] = (char)(varFileName[i] - 'a' + 'A');
    }
    size_t cap = (size_t)waveDataSize * 14u + 4096u;
    char *txt = (char *)calloc(cap, 1);
    if (!txt) return false;
    size_t off = 0;
    off += (size_t)snprintf(txt + off, cap - off,
        "\n//////////////////////////////////////////////////////////////////////////////////\n"
        "//                                                                              //\n"
        "// WaveAsCode exporter v1.1 - Wave data exported as an array of bytes           //\n"
        "//                                                                              //\n"
        "//////////////////////////////////////////////////////////////////////////////////\n\n");
    off += (size_t)snprintf(txt + off, cap - off,
        "// Wave data information\n"
        "#define %s_FRAME_COUNT      %u\n"
        "#define %s_SAMPLE_RATE      %u\n"
        "#define %s_SAMPLE_SIZE      %u\n"
        "#define %s_CHANNELS         %u\n\n",
        varFileName, wave.frameCount, varFileName, wave.sampleRate,
        varFileName, wave.sampleSize, varFileName, wave.channels);
    if (wave.sampleSize == 32) {
        int count = waveDataSize / 4;
        const float *p = (const float *)wave.data;
        off += (size_t)snprintf(txt + off, cap - off,
                                "static float %s_DATA[%i] = {\n", varFileName, count);
        for (int i = 0; i < count && off + 32 < cap; i++) {
            off += (size_t)snprintf(txt + off, cap - off,
                                    ((i % 20 == 19) ? "%.4ff,\n" : "%.4ff, "), p[i]);
        }
        off += (size_t)snprintf(txt + off, cap - off, "\n};\n");
    } else {
        const unsigned char *p = (const unsigned char *)wave.data;
        off += (size_t)snprintf(txt + off, cap - off,
                                "static unsigned char %s_DATA[%i] = {\n", varFileName,
                                waveDataSize);
        for (int i = 0; i < waveDataSize && off + 16 < cap; i++) {
            off += (size_t)snprintf(txt + off, cap - off,
                                    ((i % 20 == 19) ? "0x%x,\n" : "0x%x, "), p[i]);
        }
        off += (size_t)snprintf(txt + off, cap - off, "\n};\n");
    }
    bool result = SaveFileText(fileName, txt);
    free(txt);
    if (result) wave_log(LOG_INFO, "FILEIO: [%s] Wave as code exported successfully", fileName);
    else wave_log(LOG_WARNING, "FILEIO: [%s] Failed to export wave as code", fileName);
    return result;
}
